#pragma once
#include <__xl_runtime/xrt_decl.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct xl_mnn_model xl_mnn_model;
typedef struct xl_mnn_result xl_mnn_result;
xl_mnn_model *xl_mnn_load(const char *graph, size_t size);
void xl_mnn_close(xl_mnn_model *model);
int xl_mnn_ports(xl_mnn_model *model, int output);
int xl_mnn_dim(xl_mnn_model *model, int output, int port, int axis);
const char *xl_mnn_name(xl_mnn_model *model, int output, int port);
xl_mnn_result *xl_mnn_infer(xl_mnn_model *model, const float *values, int count);
xl_mnn_result *xl_mnn_infer_bytes(xl_mnn_model *model, const char *values, size_t size);
void xl_mnn_release(xl_mnn_result *result);
int xl_mnn_outputs(xl_mnn_result *result);
int xl_mnn_size(xl_mnn_result *result, int port);
double xl_mnn_value(xl_mnn_result *result, int port, int index);
xbytesview xl_mnn_bytes(xl_mnn_result *result, int port);

#ifdef __cplusplus
}
#endif
