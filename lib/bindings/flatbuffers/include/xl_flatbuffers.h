#pragma once
#include <__xl_runtime/xrt_decl.h>

#ifdef __cplusplus
extern "C" {
#endif

void *xl_fb_open(const char *definition, int prefixed, int defaults);
void xl_fb_close(void *schema);
xstrview xl_fb_error(void *schema);
xstrview xl_fb_identifier(void *schema);
xbytesview xl_fb_schema(void *schema);
int xl_fb_encode(void *schema, const char *json);
xbytesview xl_fb_bytes(void *schema);
int xl_fb_read(void *schema, const char *data, size_t length, int decode);
xstrview xl_fb_text(void *schema);

#ifdef __cplusplus
}
#endif
