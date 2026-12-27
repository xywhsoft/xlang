#pragma once
#include <__xl_runtime/xrt_decl.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct xl_ncnn_model xl_ncnn_model;
typedef struct xl_ncnn_output xl_ncnn_output;
xl_ncnn_model *xl_ncnn_load(const char *param, const char *weights, size_t size);
void xl_ncnn_close(xl_ncnn_model *model);
const char *xl_ncnn_input(xl_ncnn_model *model);
int xl_ncnn_count(xl_ncnn_model *model);
const char *xl_ncnn_name(xl_ncnn_model *model, int index);
xl_ncnn_output *xl_ncnn_infer(xl_ncnn_model *model, const float *data, int count,
                              int width, int height, int channels, const char *output);
void xl_ncnn_release(xl_ncnn_output *result);
int xl_ncnn_dim(xl_ncnn_output *result, int axis);
double xl_ncnn_value(xl_ncnn_output *result, int index);
xbytesview xl_ncnn_bytes(xl_ncnn_output *result);

#ifdef __cplusplus
}
#endif
