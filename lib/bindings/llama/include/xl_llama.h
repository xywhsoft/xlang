#pragma once
#include <__xl_runtime/xrt_decl.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct xl_llama_model xl_llama_model;
typedef struct xl_llama_result xl_llama_result;
typedef struct xl_llama_stream xl_llama_stream;
xl_llama_model *xl_llama_load(const char *path, int context, int threads);
void xl_llama_close(xl_llama_model *model);
int xl_llama_vocab(xl_llama_model *model);
int xl_llama_context(xl_llama_model *model);
xl_llama_result *xl_llama_encode(xl_llama_model *model, const char *text, size_t size, int special);
xl_llama_result *xl_llama_decode(xl_llama_model *model, const int *ids, int count);
xl_llama_result *xl_llama_run(xl_llama_model *model, const char *text, size_t size, int length,
                              double temperature, int top_k, double top_p, int seed);
int xl_llama_busy(xl_llama_model *model);
xl_llama_stream *xl_llama_start(xl_llama_model *model, const char *text, size_t size, int length,
                                double temperature, int top_k, double top_p, int seed);
int xl_llama_input_count(xl_llama_stream *stream);
xl_llama_result *xl_llama_read(xl_llama_stream *stream, int count);
void xl_llama_finish(xl_llama_stream *stream);
void xl_llama_free(xl_llama_result *result);
int xl_llama_count(xl_llama_result *result);
int xl_llama_prompt(xl_llama_result *result);
int xl_llama_stopped(xl_llama_result *result);
int xl_llama_id(xl_llama_result *result, int index);
xbytesview xl_llama_bytes(xl_llama_result *result);

#ifdef __cplusplus
}
#endif
