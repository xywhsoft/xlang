#ifndef XIMAGE_TENSOR_H
#define XIMAGE_TENSOR_H
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Tightly packed IEEE float32 NCHW output; RGB8 input may have padded rows.
 * bgr=1 changes channel order. Borrowed buffers must not overlap. Returns
 * -1 on invalid inputs, before changing output. Caller owns both buffers. */
int ximage_tensor_rgb(void *source, size_t source_size, int width, int height,
                      int stride, void *output, size_t output_size, int bgr,
                      double scale, double mean0, double mean1, double mean2,
                      double std0, double std1, double std2);
#ifdef __cplusplus
}
#endif
#endif
