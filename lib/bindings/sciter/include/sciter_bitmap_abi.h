#pragma once
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

void *xl_sciter_bitmap_open_d3d11(const char *path, unsigned width, unsigned height, int driver);
void *xl_sciter_bitmap_open(const char *path, unsigned width, unsigned height);
void xl_sciter_bitmap_discard(void *handle);
int xl_sciter_bitmap_close(void *handle);
int xl_sciter_bitmap_resize(void *handle, unsigned width, unsigned height);
int xl_sciter_bitmap_load(void *handle, const char *data, size_t length, const char *url, size_t url_length);
int xl_sciter_bitmap_paint(void *handle, void **data, size_t *length);
int xl_sciter_bitmap_region(void *handle, unsigned x, unsigned y, unsigned width, unsigned height,
                            void **data, size_t *length);
int xl_sciter_bitmap_resolution(void *handle, unsigned dpi);
int xl_sciter_bitmap_heartbeat(void *handle, unsigned ticks);
int xl_sciter_bitmap_focus(void *handle, int focused);
int xl_sciter_bitmap_key(void *handle, unsigned event, unsigned code, unsigned modifiers);
int xl_sciter_bitmap_mouse(void *handle, unsigned event, int x, int y, unsigned buttons, unsigned modifiers);

#ifdef __cplusplus
}
#endif
