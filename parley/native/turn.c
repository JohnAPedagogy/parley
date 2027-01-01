/* Smart Turn (pipecat-ai/smart-turn-v3): whether the speaker has finished. The sound is turned into 80 mel bands over
   800 frames, and an ONNX model gives the probability. ONNX Runtime is the one that Moonshine brings. */
#include <stddef.h>
#include <stdint.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "include/onnxruntime_c_api.h"

#define KEPT 128000
#define PADDING 200
#define FRAME 400
#define STEP 160
#define FRAMES 800
#define BINS 201
#define BANDS 80
#define PI 3.14159265358979323846

/* A Fourier transform of a size made of twos and one odd number, which 400 is. */
static void transform(const double *re, const double *im, size_t stride, size_t n, double *out_re, double *out_im,
                      const double *cosines, const double *sines) {
    if (n % 2) {
        for (size_t k = 0; k < n; k++) {
            double r = 0, i = 0;
            for (size_t t = 0; t < n; t++) {
                size_t a = (k * t % n) * (FRAME / n);
                r += re[t * stride] * cosines[a] + im[t * stride] * sines[a];
                i += im[t * stride] * cosines[a] - re[t * stride] * sines[a];
            }
            out_re[k] = r;
            out_im[k] = i;
        }
        return;
    }
    size_t half = n / 2;
    transform(re, im, stride * 2, half, out_re, out_im, cosines, sines);
    transform(re + stride, im + stride, stride * 2, half, out_re + half, out_im + half, cosines, sines);
    for (size_t k = 0; k < half; k++) {
        size_t a = k * (FRAME / n);
        double r = out_re[half + k] * cosines[a] + out_im[half + k] * sines[a];
        double i = out_im[half + k] * cosines[a] - out_re[half + k] * sines[a];
        double er = out_re[k], ei = out_im[k];
        out_re[k] = er + r;
        out_im[k] = ei + i;
        out_re[half + k] = er - r;
        out_im[half + k] = ei - i;
    }
}

/* The mel scale of Slaney: straight below 1,000 Hz, and logarithmic above. */
static double to_mel(double hz) { return hz < 1000 ? 3 * hz / 200 : 15 + 27 * log(hz / 1000) / log(6.4); }
static double to_hz(double mel) { return mel < 15 ? 200 * mel / 3 : 1000 * exp((mel - 15) * log(6.4) / 27); }

/* `out` holds BANDS rows of FRAMES values. */
void parley_turn_features(const float *samples, size_t count, float *out, size_t room) {
    if (room < (size_t)BANDS * FRAMES) return;
    double *sound = calloc(KEPT + 2 * PADDING, sizeof *sound);
    double *filters = calloc((size_t)BANDS * BINS, sizeof *filters);
    if (!sound || !filters) { free(sound); free(filters); return; }
    double *kept = sound + PADDING;
    size_t used = count < KEPT ? count : KEPT;
    for (size_t i = 0; i < used; i++) kept[KEPT - used + i] = samples[count - used + i];
    double mean = 0, spread = 0;
    for (size_t i = 0; i < KEPT; i++) mean += kept[i];
    mean /= KEPT;
    for (size_t i = 0; i < KEPT; i++) spread += (kept[i] - mean) * (kept[i] - mean);
    double scale = 1 / sqrt(spread / KEPT + 1e-7);
    for (size_t i = 0; i < KEPT; i++) kept[i] = (kept[i] - mean) * scale;
    for (size_t i = 0; i < PADDING; i++) {
        sound[PADDING - 1 - i] = kept[i + 1];
        kept[KEPT + i] = kept[KEPT - 2 - i];
    }

    double edges[BANDS + 2];
    double top = to_mel(8000);
    for (int i = 0; i < BANDS + 2; i++) edges[i] = to_hz(top * i / (BANDS + 1));
    for (int m = 0; m < BANDS; m++) {
        double low = edges[m], centre = edges[m + 1], high = edges[m + 2];
        for (int k = 0; k < BINS; k++) {
            double hz = k * 16000.0 / FRAME;
            double up = (hz - low) / (centre - low), down = (high - hz) / (high - centre);
            double weight = up < down ? up : down;
            if (weight > 0) filters[m * BINS + k] = weight * 2 / (high - low);
        }
    }

    double cosines[FRAME], sines[FRAME], window[FRAME];
    for (int i = 0; i < FRAME; i++) {
        cosines[i] = cos(2 * PI * i / FRAME);
        sines[i] = sin(2 * PI * i / FRAME);
        window[i] = 0.5 - 0.5 * cosines[i];
    }
    double largest = -1e30;
    for (size_t frame = 0; frame < FRAMES; frame++) {
        double re[FRAME], im[FRAME] = {0}, out_re[FRAME], out_im[FRAME], power[BINS];
        for (int i = 0; i < FRAME; i++) re[i] = sound[frame * STEP + i] * window[i];
        transform(re, im, 1, FRAME, out_re, out_im, cosines, sines);
        for (int k = 0; k < BINS; k++) power[k] = out_re[k] * out_re[k] + out_im[k] * out_im[k];
        for (int m = 0; m < BANDS; m++) {
            double sum = 0;
            for (int k = 0; k < BINS; k++) sum += filters[m * BINS + k] * power[k];
            double value = log10(sum > 1e-10 ? sum : 1e-10);
            out[m * FRAMES + frame] = (float)value;
            if (value > largest) largest = value;
        }
    }
    for (size_t i = 0; i < (size_t)BANDS * FRAMES; i++) {
        double value = out[i] > largest - 8 ? out[i] : largest - 8;
        out[i] = (float)((value + 4) / 4);
    }
    free(sound);
    free(filters);
}

typedef struct {
    const OrtApi *api;
    OrtEnv *env;
    OrtSession *session;
    OrtMemoryInfo *memory;
} turn;

static void explain(uint8_t *why, size_t room, const char *text) {
    if (room) snprintf((char *)why, room, "%s", text);
}

/* 1 when the call failed, with its reason in `why`. */
static int failed(const OrtApi *api, OrtStatus *status, uint8_t *why, size_t room) {
    if (!status) return 0;
    explain(why, room, api->GetErrorMessage(status));
    api->ReleaseStatus(status);
    return 1;
}

void parley_turn_close(uint64_t handle) {
    turn *t = (turn *)(uintptr_t)handle;
    if (!t) return;
    if (t->session) t->api->ReleaseSession(t->session);
    if (t->memory) t->api->ReleaseMemoryInfo(t->memory);
    if (t->env) t->api->ReleaseEnv(t->env);
    free(t);
}

typedef const OrtApiBase *(ORT_API_CALL *get_base)(void);

/* Opens the model. Returns 0, or -1 with the reason in `why`. */
int32_t parley_turn_open(const uint8_t *path, size_t size, uint64_t *out, uint8_t *why, size_t room) {
    wchar_t file[MAX_PATH];
    *out = 0;
    int n = size > 0 && size < MAX_PATH ? MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, (const char *)path, (int)size, file, MAX_PATH - 1) : 0;
    if (n <= 0) { explain(why, room, "the path of the model cannot be used"); return -1; }
    file[n] = 0;
    HMODULE library = LoadLibraryExW(L"onnxruntime.dll", NULL, LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
    get_base base = library ? (get_base)(void *)GetProcAddress(library, "OrtGetApiBase") : NULL;
    const OrtApi *api = base ? base()->GetApi(ORT_API_VERSION) : NULL;
    if (!api) { explain(why, room, "onnxruntime.dll is missing or too old"); return -1; }
    turn *t = calloc(1, sizeof *t);
    if (!t) { explain(why, room, "out of memory"); return -1; }
    t->api = api;
    OrtSessionOptions *options = NULL;
    int ok = !failed(api, api->CreateEnv(ORT_LOGGING_LEVEL_ERROR, "parley", &t->env), why, room)
        && !failed(api, api->CreateSessionOptions(&options), why, room)
        && !failed(api, api->CreateSession(t->env, file, options, &t->session), why, room)
        && !failed(api, api->CreateCpuMemoryInfo(OrtArenaAllocator, OrtMemTypeDefault, &t->memory), why, room);
    if (options) api->ReleaseSessionOptions(options);
    if (!ok) { parley_turn_close((uint64_t)(uintptr_t)t); return -1; }
    *out = (uint64_t)(uintptr_t)t;
    return 0;
}

/* The probability that the speaker has finished. Returns 0, or -1 with the reason in `why`. */
int32_t parley_turn_score(uint64_t handle, const float *samples, size_t count, float *score, uint8_t *why, size_t room) {
    turn *t = (turn *)(uintptr_t)handle;
    const OrtApi *api = t->api;
    size_t values = (size_t)BANDS * FRAMES;
    float *features = malloc(values * sizeof *features);
    if (!features) { explain(why, room, "out of memory"); return -1; }
    parley_turn_features(samples, count, features, values);
    const int64_t shape[3] = {1, BANDS, FRAMES};
    OrtValue *input = NULL, *output = NULL;
    OrtAllocator *allocator = NULL;
    char *name = NULL;
    float *result = NULL;
    const char *inputs[1] = {"input_features"};
    int ok = !failed(api, api->CreateTensorWithDataAsOrtValue(t->memory, features, values * sizeof *features, shape, 3,
                                                             ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT, &input), why, room)
        && !failed(api, api->GetAllocatorWithDefaultOptions(&allocator), why, room)
        && !failed(api, api->SessionGetOutputName(t->session, 0, allocator, &name), why, room);
    if (ok) {
        const char *outputs[1] = {name};
        ok = !failed(api, api->Run(t->session, NULL, inputs, (const OrtValue *const *)&input, 1, outputs, 1, &output), why, room)
            && !failed(api, api->GetTensorMutableData(output, (void **)&result), why, room);
    }
    if (ok) *score = result[0];
    if (name) allocator->Free(allocator, name);
    if (input) api->ReleaseValue(input);
    if (output) api->ReleaseValue(output);
    free(features);
    return ok ? 0 : -1;
}
#endif
