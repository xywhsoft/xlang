#pragma once
#include <__xl_runtime/xrt_decl.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct xl_ncnn_model xl_ncnn_model;
typedef struct xl_ncnn_output xl_ncnn_output;
typedef struct xl_ncnn_request xl_ncnn_request;
xl_ncnn_model *xl_ncnn_load(const char *param, const char *weights, size_t size);
void xl_ncnn_close(xl_ncnn_model *model);
const char *xl_ncnn_input(xl_ncnn_model *model);
int xl_ncnn_inputs(xl_ncnn_model *model);
const char *xl_ncnn_input_at(xl_ncnn_model *model, int index);
// The model must remain open until xl_ncnn_end. Outputs own their data.
xl_ncnn_request *xl_ncnn_begin(xl_ncnn_model *model);
int xl_ncnn_put(xl_ncnn_request *request, const char *name, const char *data, size_t bytes,
                int width, int height, int channels);
int xl_ncnn_put_values(xl_ncnn_request *request, const char *name, const float *data, int count,
                       int width, int height, int channels);
xl_ncnn_output *xl_ncnn_get(xl_ncnn_request *request, const char *output);
void xl_ncnn_end(xl_ncnn_request *request);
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
