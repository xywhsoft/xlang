#pragma once
#include <__xl_runtime/xrt_decl.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct xl_clip_model xl_clip_model;
typedef struct xl_clip_feature xl_clip_feature;
xl_clip_model *xl_clip_load(const char *text, const char *image, int threads);
void xl_clip_close(xl_clip_model *model);
xl_clip_feature *xl_clip_text(xl_clip_model *model, const int *ids, int count);
xl_clip_feature *xl_clip_image(xl_clip_model *model, const char *bytes, size_t size, int width, int height);
double xl_clip_value(xl_clip_feature *feature, int index);
void xl_clip_free(xl_clip_feature *feature);

#ifdef __cplusplus
}
#endif
