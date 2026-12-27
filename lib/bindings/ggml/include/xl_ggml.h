#pragma once
#include <__xl_runtime/xrt_decl.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct xl_ggml_graph xl_ggml_graph;
int xl_ggml_create(int memory_mib, int threads, xl_ggml_graph **result);
void xl_ggml_free(xl_ggml_graph *g);
int xl_ggml_used(xl_ggml_graph *g);
int xl_ggml_input(xl_ggml_graph *g, int rows, int cols, const float *data, int count);
int xl_ggml_load(xl_ggml_graph *g, const char *data, size_t length, const char *name);
int xl_ggml_set(xl_ggml_graph *g, int id, const float *data, int count);
int xl_ggml_rows(xl_ggml_graph *g, int id);
int xl_ggml_cols(xl_ggml_graph *g, int id);
int xl_ggml_unary(xl_ggml_graph *g, int id, int op, int rows, int cols, double eps);
int xl_ggml_binary(xl_ggml_graph *g, int id, xl_ggml_graph *other, int rhs, int op);
int xl_ggml_compute(xl_ggml_graph *g, int id);
double xl_ggml_value(xl_ggml_graph *g, int id, int index);
xbytesview xl_ggml_bytes(xl_ggml_graph *g, int id);

#ifdef __cplusplus
}
#endif
