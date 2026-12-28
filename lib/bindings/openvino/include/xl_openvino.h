#pragma once
#include <__xl_runtime/xrt_decl.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct xl_ov_model xl_ov_model;
typedef struct xl_ov_result xl_ov_result;
xl_ov_model *xl_ov_load(const char *graph, size_t size, const char *weights, size_t length);
xl_ov_model *xl_ov_load_shaped(const int *spec, int spec_length, const char *graph, size_t size,
                               const char *weights, size_t length);
void xl_ov_close(xl_ov_model *model);
int xl_ov_ports(xl_ov_model *model, int output);
int xl_ov_dim(xl_ov_model *model, int output, int port, int axis);
const char *xl_ov_name(xl_ov_model *model, int output, int port);
xl_ov_result *xl_ov_infer(xl_ov_model *model, const float *values, int count);
xl_ov_result *xl_ov_infer_bytes(xl_ov_model *model, const char *values, size_t size);
void xl_ov_release(xl_ov_result *result);
int xl_ov_outputs(xl_ov_result *result);
int xl_ov_size(xl_ov_result *result, int port);
double xl_ov_value(xl_ov_result *result, int port, int index);
xbytesview xl_ov_bytes(xl_ov_result *result, int port);

#ifdef __cplusplus
}
#endif
