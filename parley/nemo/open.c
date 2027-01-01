/* Fills the large option structures of NVIDIA's header, so that Blood needs to know only a small one. */
#include <stdint.h>

#include "include/nemo_speech/asr.h"

/* Mirrored by `CRequest` in c.blood. */
struct parley_nemo_request {
    const char *language;
    const char *translate_to;
    float boost;
    int32_t max_alternatives;
    int32_t stop_history_eou_ms;
    uint8_t punctuation, verbatim, profanity_filter, drafts;
};

static nemo_speech_asr_recognition_options options_of(const struct parley_nemo_request *r,
                                                      nemo_speech_asr_speech_context *context,
                                                      const char *const *terms, size_t count) {
    nemo_speech_asr_recognition_options o = nemo_speech_asr_recognition_options_default();
    o.language_code = r->language[0] ? r->language : NULL;
    o.target_language = r->translate_to[0] ? r->translate_to : NULL;
    o.interim_results = r->drafts != 0;
    o.enable_word_time_offsets = true;
    o.enable_automatic_punctuation = r->punctuation != 0;
    o.verbatim_transcripts = r->verbatim != 0;
    o.profanity_filter = r->profanity_filter != 0;
    o.stop_history_eou_ms = r->stop_history_eou_ms;
    o.max_alternatives = r->max_alternatives;
    if (count > 0) {
        context->size = sizeof *context;
        context->phrases = terms;
        context->phrase_count = count;
        context->boost = r->boost;
        o.speech_contexts = context;
        o.speech_context_count = 1;
    }
    return o;
}

int32_t parley_nemo_open(const char *path, int32_t gpu, uint64_t *out) {
    nemo_speech_asr_backend_config backend = {.size = sizeof backend, .gpu = gpu};
    nemo_speech_asr_model_config model = {.size = sizeof model, .path = path};
    nemo_speech_asr_recognizer_config config = {.size = sizeof config, .backend = &backend, .model = &model};
    nemo_speech_asr_recognizer *recognizer = NULL;
    int32_t status = nemo_speech_asr_create(&config, &recognizer);
    *out = (uint64_t)(uintptr_t)recognizer;
    return status;
}

int32_t parley_nemo_recognize(uint64_t recognizer, const struct parley_nemo_request *request,
                              const char *const *terms, size_t count, const float *samples, size_t size,
                              int32_t rate, uint64_t *out) {
    nemo_speech_asr_speech_context context = {0};
    nemo_speech_asr_recognition_options o = options_of(request, &context, terms, count);
    nemo_speech_asr_result *result = NULL;
    int32_t status = nemo_speech_asr_recognize_f32((nemo_speech_asr_recognizer *)(uintptr_t)recognizer, &o,
                                                   samples, size, rate, &result);
    *out = (uint64_t)(uintptr_t)result;
    return status;
}

int32_t parley_nemo_listen(uint64_t recognizer, const struct parley_nemo_request *request,
                           const char *const *terms, size_t count, uint64_t *out) {
    nemo_speech_asr_speech_context context = {0};
    nemo_speech_asr_recognition_options o = options_of(request, &context, terms, count);
    nemo_speech_asr_stream *stream = NULL;
    int32_t status = nemo_speech_asr_streaming_recognize((nemo_speech_asr_recognizer *)(uintptr_t)recognizer, &o,
                                                         &stream);
    *out = (uint64_t)(uintptr_t)stream;
    return status;
}
