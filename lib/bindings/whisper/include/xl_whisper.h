#pragma once
#include <__xl_runtime/xrt_decl.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct xl_whisper_model xl_whisper_model;
typedef struct xl_whisper_result xl_whisper_result;
xl_whisper_model *xl_whisper_load(const char *data, size_t size);
void xl_whisper_close(xl_whisper_model *model);
int xl_whisper_multilingual(xl_whisper_model *model);
xl_whisper_result *xl_whisper_run(xl_whisper_model *model, const char *data, size_t size,
                                  int wave, const char *language, int translate, int threads);
xl_whisper_result *xl_whisper_run_pcm(xl_whisper_model *model, const char *data, size_t size,
                                      int rate, int channels, const char *language, int translate, int threads);
void xl_whisper_free(xl_whisper_result *result);
int xl_whisper_count(xl_whisper_result *result);
const char *xl_whisper_language(xl_whisper_result *result);
const char *xl_whisper_text(xl_whisper_result *result, int index);
int xl_whisper_time(xl_whisper_result *result, int index, int end);

#ifdef __cplusplus
}
#endif
