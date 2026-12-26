#pragma once
#include <__xl_runtime/xrt_decl.h>

#ifdef __cplusplus
extern "C" {
#endif

void *xl_hb_open(const char *data, size_t size, int index);
void xl_hb_close(void *font);
int xl_hb_info(void *font, int field);
void xl_hb_scale(void *font, int x, int y);
int xl_hb_variations(void *font, const char *axes);
int xl_hb_nominal(void *font, int codepoint);
int xl_hb_extents(void *font, int glyph, int *left, int *top, int *width, int *height);
int xl_hb_shape(void *font, xstrview text, const char *direction, const char *script,
                const char *language, const char *features);
const char *xl_hb_property(void *font, int field);
int xl_hb_glyph(void *font, int i, int *cluster, int *ax, int *ay, int *dx, int *dy, int *flags);
int xl_hb_detect(xstrview text);
double xl_hb_sum(const char *values);

#ifdef __cplusplus
}
#endif
