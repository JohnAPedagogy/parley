/* The microphone and loudspeaker of Windows (WASAPI). The microphone is read on its own thread into a 60 second
   buffer, and the loudspeaker is written on its own thread. Blood asks when it is ready: nothing here calls Blood.
   The device named "parley-test" needs no sound card and is for the tests. */
#include <stddef.h>
#include <stdint.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define COBJMACROS
#include <windows.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <functiondiscoverykeys_devpkey.h>
#include <stdlib.h>
#include <string.h>

/* The Windows identifiers, written out because no library of the SDK gives them all to C. */
static const GUID OUR_ENUMERATOR_CLASS = {0xBCDE0395, 0xE52F, 0x467C, {0x8E, 0x3D, 0xC4, 0x57, 0x92, 0x91, 0x69, 0x2E}};
static const GUID OUR_ENUMERATOR = {0xA95664D2, 0x9614, 0x4F35, {0xA7, 0x46, 0xDE, 0x8D, 0xB6, 0x36, 0x17, 0xE6}};
static const GUID OUR_CLIENT = {0x1CB9AD4C, 0xDBFA, 0x4c32, {0xB1, 0x78, 0xC2, 0xF5, 0x68, 0xA7, 0x03, 0xB2}};
static const GUID OUR_CLIENT2 = {0x726778CD, 0xF60A, 0x4eda, {0x82, 0xDE, 0xE4, 0x76, 0x10, 0xCD, 0x78, 0xAA}};
static const GUID OUR_CAPTURE = {0xC8ADBD64, 0xE71E, 0x48a0, {0xA4, 0xDE, 0x18, 0x5C, 0x39, 0x5C, 0xD3, 0x17}};
static const GUID OUR_RENDER = {0xF294ACFC, 0x3146, 0x4483, {0xA7, 0xBF, 0xAD, 0xDC, 0xA7, 0xC2, 0x60, 0xE2}};
static const GUID OUR_EFFECTS = {0x4460B3AE, 0x4B44, 0x4527, {0x86, 0x76, 0x75, 0x48, 0xA8, 0xAC, 0xD2, 0x60}};
static const GUID OUR_ECHO = {0x6f64adbe, 0x8211, 0x11e2, {0x8c, 0x70, 0x2c, 0x27, 0xd7, 0xf0, 0x01, 0xfa}};

#define CAPTURE_RATE 16000
#define CAPTURE_SIZE (CAPTURE_RATE * 60)
#define WRITE_BLOCK 1024

/* -1: the buffer filled before it was read, so sound was lost. -2: the device stopped working. */
#define LOST_SOUND -1
#define DEVICE_FAILED -2

typedef struct {
    CRITICAL_SECTION lock;
    CONDITION_VARIABLE changed;
    HANDLE thread, ready;
    float *buffer;
    size_t start, count;
    int closing, failed, overflowed, test, cancels_echo;
    uint32_t longest_ms;
    wchar_t name[256];
} capture;

typedef struct {
    CRITICAL_SECTION lock;
    CONDITION_VARIABLE changed, drained;
    HANDLE thread, ready;
    float *queue;
    size_t count, capacity;
    uint32_t rate;
    int closing, stopping, busy, failed, test, writers, closed_while_writing;
    float *written;
    size_t written_count, written_capacity, blocks;
    wchar_t name[256];
} playback;

static int wide_name(const uint8_t *name, size_t size, wchar_t *out, int room) {
    if (size == 0) { out[0] = 0; return 1; }
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, (const char *)name, (int)size, out, room - 1);
    if (n <= 0) return 0;
    out[n] = 0;
    return 1;
}

static IMMDeviceEnumerator *enumerator(void) {
    IMMDeviceEnumerator *e = NULL;
    if (FAILED(CoCreateInstance(&OUR_ENUMERATOR_CLASS, NULL, CLSCTX_ALL, &OUR_ENUMERATOR, (void **)&e)))
        return NULL;
    return e;
}

static int friendly_name(IMMDevice *device, wchar_t *out, size_t room) {
    IPropertyStore *store = NULL;
    PROPVARIANT value;
    int found = 0;
    if (FAILED(IMMDevice_OpenPropertyStore(device, STGM_READ, &store))) return 0;
    PropVariantInit(&value);
    if (SUCCEEDED(IPropertyStore_GetValue(store, &PKEY_Device_FriendlyName, &value)) && value.vt == VT_LPWSTR) {
        wcsncpy_s(out, room, value.pwszVal, _TRUNCATE);
        found = 1;
    }
    PropVariantClear(&value);
    IPropertyStore_Release(store);
    return found;
}

/* The device of that name, or the one that Windows uses when the name is empty. */
static IMMDevice *find_device(EDataFlow flow, const wchar_t *name) {
    IMMDeviceEnumerator *e = enumerator();
    IMMDevice *found = NULL;
    if (!e) return NULL;
    if (name[0] == 0) {
        if (FAILED(IMMDeviceEnumerator_GetDefaultAudioEndpoint(e, flow, eCommunications, &found))) found = NULL;
    } else {
        IMMDeviceCollection *all = NULL;
        UINT count = 0;
        if (SUCCEEDED(IMMDeviceEnumerator_EnumAudioEndpoints(e, flow, DEVICE_STATE_ACTIVE, &all))) {
            IMMDeviceCollection_GetCount(all, &count);
            for (UINT i = 0; i < count && !found; i++) {
                IMMDevice *device = NULL;
                wchar_t its[256];
                if (FAILED(IMMDeviceCollection_Item(all, i, &device))) continue;
                if (friendly_name(device, its, 256) && wcscmp(its, name) == 0) found = device;
                else IMMDevice_Release(device);
            }
            IMMDeviceCollection_Release(all);
        }
    }
    IMMDeviceEnumerator_Release(e);
    return found;
}

/* The names of the active devices, one on each line. Returns the bytes needed, or -2. */
int64_t parley_sound_list(int32_t microphones, uint8_t *out, size_t room) {
    HRESULT com = CoInitializeEx(NULL, COINIT_MULTITHREADED);
    IMMDeviceEnumerator *e = enumerator();
    IMMDeviceCollection *all = NULL;
    UINT count = 0;
    int64_t needed = DEVICE_FAILED;
    if (e && SUCCEEDED(IMMDeviceEnumerator_EnumAudioEndpoints(e, microphones ? eCapture : eRender, DEVICE_STATE_ACTIVE, &all))) {
        needed = 0;
        IMMDeviceCollection_GetCount(all, &count);
        for (UINT i = 0; i < count; i++) {
            IMMDevice *device = NULL;
            wchar_t name[256];
            char utf8[800];
            if (FAILED(IMMDeviceCollection_Item(all, i, &device))) continue;
            if (friendly_name(device, name, 256)) {
                int n = WideCharToMultiByte(CP_UTF8, 0, name, -1, utf8, sizeof utf8, NULL, NULL);
                if (n > 0) {
                    utf8[n - 1] = '\n';
                    if ((size_t)needed + n <= room) memcpy(out + needed, utf8, n);
                    needed += n;
                }
            }
            IMMDevice_Release(device);
        }
        IMMDeviceCollection_Release(all);
    }
    if (e) IMMDeviceEnumerator_Release(e);
    if (SUCCEEDED(com)) CoUninitialize();
    return needed;
}

/* Adds to the buffer. Called with the lock held. */
static void keep(capture *c, const float *samples, size_t n) {
    for (size_t i = 0; i < n; i++) {
        if (c->count == CAPTURE_SIZE) { c->overflowed = 1; break; }
        c->buffer[(c->start + c->count) % CAPTURE_SIZE] = samples ? samples[i] : 0.0f;
        c->count++;
    }
    WakeAllConditionVariable(&c->changed);
}

static void capture_test(capture *c) {
    float block[WRITE_BLOCK];
    size_t next = 0;
    SetEvent(c->ready);
    for (;;) {
        Sleep(16);
        for (int i = 0; i < WRITE_BLOCK; i++) block[i] = (float)next++;
        ULONGLONG before = GetTickCount64();
        EnterCriticalSection(&c->lock);
        if (c->closing) { LeaveCriticalSection(&c->lock); return; }
        keep(c, block, WRITE_BLOCK);
        LeaveCriticalSection(&c->lock);
        uint32_t took = (uint32_t)(GetTickCount64() - before);
        if (took > c->longest_ms) c->longest_ms = took;
    }
}

static int echo_is_cancelled(IAudioClient2 *client) {
    IAudioEffectsManager *effects = NULL;
    int found = 0;
    /* Windows build 22000 or later. Older ones do not say, which counts as no. */
    if (FAILED(IAudioClient2_GetService(client, &OUR_EFFECTS, (void **)&effects))) return 0;
    AUDIO_EFFECT *list = NULL;
    UINT32 count = 0;
    if (SUCCEEDED(IAudioEffectsManager_GetAudioEffects(effects, &list, &count))) {
        for (UINT32 i = 0; i < count; i++)
            if (IsEqualGUID(&list[i].id, &OUR_ECHO) && list[i].state == AUDIO_EFFECT_STATE_ON)
                found = 1;
        CoTaskMemFree(list);
    }
    IAudioEffectsManager_Release(effects);
    return found;
}

static WAVEFORMATEX mono_float(uint32_t rate) {
    WAVEFORMATEX f = {0};
    f.wFormatTag = 3; /* float */
    f.nChannels = 1;
    f.nSamplesPerSec = rate;
    f.wBitsPerSample = 32;
    f.nBlockAlign = 4;
    f.nAvgBytesPerSec = rate * 4;
    return f;
}

static DWORD WINAPI capture_thread(LPVOID given) {
    capture *c = given;
    IMMDevice *device = NULL;
    IAudioClient2 *client = NULL;
    IAudioCaptureClient *reader = NULL;
    WAVEFORMATEX format = mono_float(CAPTURE_RATE);
    HRESULT com;
    if (c->test) { capture_test(c); return 0; }
    com = CoInitializeEx(NULL, COINIT_MULTITHREADED);
    device = find_device(eCapture, c->name);
    if (!device || FAILED(IMMDevice_Activate(device, &OUR_CLIENT2, CLSCTX_ALL, NULL, (void **)&client))) goto failed;
    AudioClientProperties properties = {0};
    properties.cbSize = sizeof properties;
    properties.eCategory = AudioCategory_Communications; /* asks Windows to cancel the echo */
    IAudioClient2_SetClientProperties(client, &properties);
    if (FAILED(IAudioClient2_Initialize(client, AUDCLNT_SHAREMODE_SHARED,
                                        AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY,
                                        2000000, 0, &format, NULL))) goto failed;
    if (FAILED(IAudioClient2_GetService(client, &OUR_CAPTURE, (void **)&reader))) goto failed;
    c->cancels_echo = echo_is_cancelled(client);
    if (FAILED(IAudioClient2_Start(client))) goto failed;
    SetEvent(c->ready);
    for (;;) {
        UINT32 frames = 0;
        Sleep(10);
        EnterCriticalSection(&c->lock);
        int closing = c->closing;
        LeaveCriticalSection(&c->lock);
        if (closing) break;
        HRESULT hr = IAudioCaptureClient_GetNextPacketSize(reader, &frames);
        while (SUCCEEDED(hr) && frames > 0) {
            BYTE *data = NULL;
            UINT32 n = 0;
            DWORD flags = 0;
            hr = IAudioCaptureClient_GetBuffer(reader, &data, &n, &flags, NULL, NULL);
            if (FAILED(hr)) break;
            EnterCriticalSection(&c->lock);
            keep(c, (flags & AUDCLNT_BUFFERFLAGS_SILENT) ? NULL : (const float *)data, n);
            LeaveCriticalSection(&c->lock);
            IAudioCaptureClient_ReleaseBuffer(reader, n);
            hr = IAudioCaptureClient_GetNextPacketSize(reader, &frames);
        }
        if (FAILED(hr)) goto failed;
    }
    IAudioClient2_Stop(client);
    goto done;
failed:
    EnterCriticalSection(&c->lock);
    c->failed = 1;
    WakeAllConditionVariable(&c->changed);
    LeaveCriticalSection(&c->lock);
    SetEvent(c->ready);
done:
    if (reader) IAudioCaptureClient_Release(reader);
    if (client) IAudioClient2_Release(client);
    if (device) IMMDevice_Release(device);
    if (SUCCEEDED(com)) CoUninitialize();
    return 0;
}

void parley_sound_close_capture(uint64_t handle) {
    capture *c = (capture *)(uintptr_t)handle;
    if (!c) return;
    EnterCriticalSection(&c->lock);
    c->closing = 1;
    LeaveCriticalSection(&c->lock);
    if (c->thread) { WaitForSingleObject(c->thread, INFINITE); CloseHandle(c->thread); }
    if (c->ready) CloseHandle(c->ready);
    DeleteCriticalSection(&c->lock);
    free(c->buffer);
    free(c);
}

/* Starts listening. Returns 0 when the microphone cannot be opened. */
uint64_t parley_sound_open_capture(const uint8_t *name, size_t size) {
    capture *c = calloc(1, sizeof *c);
    if (!c) return 0;
    InitializeCriticalSection(&c->lock);
    InitializeConditionVariable(&c->changed);
    c->buffer = malloc(CAPTURE_SIZE * sizeof(float));
    c->ready = CreateEventW(NULL, TRUE, FALSE, NULL);
    c->test = size == 11 && memcmp(name, "parley-test", 11) == 0;
    if (c->buffer && c->ready && wide_name(name, size, c->name, 256))
        c->thread = CreateThread(NULL, 0, capture_thread, c, 0, NULL);
    if (c->thread) WaitForSingleObject(c->ready, INFINITE);
    if (!c->thread || c->failed) { parley_sound_close_capture((uint64_t)(uintptr_t)c); return 0; }
    return (uint64_t)(uintptr_t)c;
}

/* The samples since the last call, waiting up to `wait_ms` for some. Returns how many, LOST_SOUND or DEVICE_FAILED. */
int64_t parley_sound_read(uint64_t handle, float *out, size_t room, uint32_t wait_ms) {
    capture *c = (capture *)(uintptr_t)handle;
    int64_t n;
    EnterCriticalSection(&c->lock);
    if (c->count == 0 && !c->failed && !c->overflowed) SleepConditionVariableCS(&c->changed, &c->lock, wait_ms);
    if (c->overflowed) {
        /* Reported once. What is in the buffer is old and has a hole after it, so reading starts again. */
        n = LOST_SOUND;
        c->overflowed = 0;
        c->count = 0;
    }
    else if (c->count == 0 && c->failed) n = DEVICE_FAILED;
    else {
        n = (int64_t)(c->count < room ? c->count : room);
        for (int64_t i = 0; i < n; i++) out[i] = c->buffer[(c->start + i) % CAPTURE_SIZE];
        c->start = (c->start + n) % CAPTURE_SIZE;
        c->count -= n;
    }
    LeaveCriticalSection(&c->lock);
    return n;
}

int32_t parley_sound_cancels_echo(uint64_t handle) { return ((capture *)(uintptr_t)handle)->cancels_echo; }

uint32_t parley_sound_test_longest_capture_ms(uint64_t handle) { return ((capture *)(uintptr_t)handle)->longest_ms; }

/* The Windows side of one output stream, used only by its writer thread. */
typedef struct {
    IMMDevice *device;
    IAudioClient *client;
    IAudioRenderClient *writer;
    UINT32 frames;
    uint32_t rate;
} output;

static void close_output(output *o) {
    if (o->client) IAudioClient_Stop(o->client);
    if (o->writer) IAudioRenderClient_Release(o->writer);
    if (o->client) IAudioClient_Release(o->client);
    if (o->device) IMMDevice_Release(o->device);
    memset(o, 0, sizeof *o);
}

static int open_output(output *o, const wchar_t *name, uint32_t rate) {
    WAVEFORMATEX format = mono_float(rate);
    if (o->client && o->rate == rate) return 1;
    close_output(o);
    o->device = find_device(eRender, name);
    if (!o->device || FAILED(IMMDevice_Activate(o->device, &OUR_CLIENT, CLSCTX_ALL, NULL, (void **)&o->client))) return 0;
    if (FAILED(IAudioClient_Initialize(o->client, AUDCLNT_SHAREMODE_SHARED,
                                       AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY,
                                       1000000, 0, &format, NULL))) return 0;
    if (FAILED(IAudioClient_GetBufferSize(o->client, &o->frames))) return 0;
    if (FAILED(IAudioClient_GetService(o->client, &OUR_RENDER, (void **)&o->writer))) return 0;
    if (FAILED(IAudioClient_Start(o->client))) return 0;
    o->rate = rate;
    return 1;
}

/* Writes one short block. Returns 0 when the device fails. */
static int write_block(playback *p, output *o, const float *block, size_t n, uint32_t rate) {
    if (p->test) {
        Sleep(2);
        EnterCriticalSection(&p->lock);
        if (p->written_count + n > p->written_capacity) {
            size_t bigger = (p->written_count + n) * 2;
            float *more = realloc(p->written, bigger * sizeof(float));
            if (!more) { LeaveCriticalSection(&p->lock); return 0; }
            p->written = more;
            p->written_capacity = bigger;
        }
        memcpy(p->written + p->written_count, block, n * sizeof(float));
        p->written_count += n;
        p->blocks++;
        LeaveCriticalSection(&p->lock);
        return 1;
    }
    if (!open_output(o, p->name, rate)) return 0;
    size_t done = 0;
    while (done < n) {
        UINT32 padding = 0;
        BYTE *data = NULL;
        if (FAILED(IAudioClient_GetCurrentPadding(o->client, &padding))) return 0;
        UINT32 room = o->frames - padding;
        if (room == 0) { Sleep(5); continue; }
        if (room > n - done) room = (UINT32)(n - done);
        if (FAILED(IAudioRenderClient_GetBuffer(o->writer, room, &data))) return 0;
        memcpy(data, block + done, room * sizeof(float));
        if (FAILED(IAudioRenderClient_ReleaseBuffer(o->writer, room, 0))) return 0;
        done += room;
    }
    return 1;
}

/* The one thread that touches the stream, so that `stop` never closes it while it is being written. */
static DWORD WINAPI playback_thread(LPVOID given) {
    playback *p = given;
    output o = {0};
    float block[WRITE_BLOCK];
    HRESULT com = p->test ? E_FAIL : CoInitializeEx(NULL, COINIT_MULTITHREADED);
    EnterCriticalSection(&p->lock);
    p->writers++;
    SetEvent(p->ready);
    for (;;) {
        while (!p->closing && !p->stopping && p->count == 0) {
            /* What was handed to Windows may still be sounding. */
            UINT32 padding = 0;
            if (o.client && SUCCEEDED(IAudioClient_GetCurrentPadding(o.client, &padding)) && padding > 0) {
                SleepConditionVariableCS(&p->changed, &p->lock, 5);
                continue;
            }
            p->busy = 0;
            WakeAllConditionVariable(&p->drained);
            SleepConditionVariableCS(&p->changed, &p->lock, INFINITE);
        }
        if (p->closing) break;
        if (p->stopping) {
            if (o.client) {
                IAudioClient_Stop(o.client);
                IAudioClient_Reset(o.client);
                IAudioClient_Start(o.client);
            }
            p->count = 0;
            p->busy = 0;
            p->stopping = 0;
            WakeAllConditionVariable(&p->drained);
            continue;
        }
        size_t n = p->count < WRITE_BLOCK ? p->count : WRITE_BLOCK;
        uint32_t rate = p->rate;
        memcpy(block, p->queue, n * sizeof(float));
        memmove(p->queue, p->queue + n, (p->count - n) * sizeof(float));
        p->count -= n;
        LeaveCriticalSection(&p->lock);
        int ok = write_block(p, &o, block, n, rate);
        EnterCriticalSection(&p->lock);
        if (!ok) { p->failed = 1; p->count = 0; }
    }
    p->writers--;
    p->busy = 0;
    WakeAllConditionVariable(&p->drained);
    LeaveCriticalSection(&p->lock);
    close_output(&o);
    if (SUCCEEDED(com)) CoUninitialize();
    return 0;
}

void parley_sound_close_playback(uint64_t handle) {
    playback *p = (playback *)(uintptr_t)handle;
    if (!p) return;
    EnterCriticalSection(&p->lock);
    p->closing = 1;
    WakeAllConditionVariable(&p->changed);
    LeaveCriticalSection(&p->lock);
    if (p->thread) { WaitForSingleObject(p->thread, INFINITE); CloseHandle(p->thread); }
    if (p->ready) CloseHandle(p->ready);
    DeleteCriticalSection(&p->lock);
    free(p->queue);
    free(p->written);
    free(p);
}

/* Returns 0 when there is no such loudspeaker. */
uint64_t parley_sound_open_playback(const uint8_t *name, size_t size) {
    playback *p = calloc(1, sizeof *p);
    if (!p) return 0;
    InitializeCriticalSection(&p->lock);
    InitializeConditionVariable(&p->changed);
    InitializeConditionVariable(&p->drained);
    p->ready = CreateEventW(NULL, TRUE, FALSE, NULL);
    p->test = size == 11 && memcmp(name, "parley-test", 11) == 0;
    int ok = p->ready && wide_name(name, size, p->name, 256);
    if (ok && !p->test) {
        HRESULT com = CoInitializeEx(NULL, COINIT_MULTITHREADED);
        IMMDevice *device = find_device(eRender, p->name);
        if (device) IMMDevice_Release(device);
        else ok = 0;
        if (SUCCEEDED(com)) CoUninitialize();
    }
    if (ok) p->thread = CreateThread(NULL, 0, playback_thread, p, 0, NULL);
    if (p->thread) WaitForSingleObject(p->ready, INFINITE);
    if (!p->thread) { parley_sound_close_playback((uint64_t)(uintptr_t)p); return 0; }
    return (uint64_t)(uintptr_t)p;
}

/* Queues the samples after any that are still to be played. Returns 0, or DEVICE_FAILED. */
int32_t parley_sound_play(uint64_t handle, const float *samples, size_t n, uint32_t rate) {
    playback *p = (playback *)(uintptr_t)handle;
    int32_t status = 0;
    EnterCriticalSection(&p->lock);
    /* A new rate starts only once the sound before it has gone to the device. */
    while (p->count > 0 && p->rate != rate && !p->failed) SleepConditionVariableCS(&p->drained, &p->lock, 5);
    if (p->count + n > p->capacity) {
        float *more = realloc(p->queue, (p->count + n) * sizeof(float));
        if (more) { p->queue = more; p->capacity = p->count + n; }
        else status = DEVICE_FAILED;
    }
    if (p->failed) { status = DEVICE_FAILED; p->failed = 0; }
    if (status == 0 && n > 0) {
        memcpy(p->queue + p->count, samples, n * sizeof(float));
        p->count += n;
        p->rate = rate;
        p->busy = 1;
        WakeAllConditionVariable(&p->changed);
    }
    LeaveCriticalSection(&p->lock);
    return status;
}

int32_t parley_sound_playing(uint64_t handle) {
    playback *p = (playback *)(uintptr_t)handle;
    EnterCriticalSection(&p->lock);
    int busy = p->busy;
    LeaveCriticalSection(&p->lock);
    return busy;
}

/* Drops what is queued, and returns when the writer has stopped the sound. */
void parley_sound_stop(uint64_t handle) {
    playback *p = (playback *)(uintptr_t)handle;
    EnterCriticalSection(&p->lock);
    p->stopping = 1;
    WakeAllConditionVariable(&p->changed);
    while (p->stopping) SleepConditionVariableCS(&p->drained, &p->lock, 5);
    LeaveCriticalSection(&p->lock);
}

uint64_t parley_sound_test_blocks(uint64_t handle) { return ((playback *)(uintptr_t)handle)->blocks; }
int32_t parley_sound_test_writers(uint64_t handle) { return ((playback *)(uintptr_t)handle)->writers; }
int32_t parley_sound_test_closed_while_writing(uint64_t handle) { return ((playback *)(uintptr_t)handle)->closed_while_writing; }

uint64_t parley_sound_test_written(uint64_t handle, float *out, size_t room) {
    playback *p = (playback *)(uintptr_t)handle;
    EnterCriticalSection(&p->lock);
    size_t n = p->written_count < room ? p->written_count : room;
    memcpy(out, p->written, n * sizeof(float));
    LeaveCriticalSection(&p->lock);
    return n;
}
#endif
