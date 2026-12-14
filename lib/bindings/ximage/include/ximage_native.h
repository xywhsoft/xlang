#ifndef XIMAGE_NATIVE_H
#define XIMAGE_NATIVE_H
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Input RGB8 is read-only. Caller owns output, which must not overlap input.
 * Coordinates are TL,TR,BR,BL; strict convex ordered quadrilateral contained
 * in the source image. Output samples map pixel centers at its corners to the
 * given corners, using bilinear RGB interpolation and round-half-up. Invalid
 * input returns -1 without writing; memory accessibility is caller's duty. */
int ximage_perspective(void *source, size_t source_size, int sw, int sh,
                       int stride, double x0,double y0,double x1,double y1,
                       double x2,double y2,double x3,double y3,
                       void *output,size_t output_size,int ow,int oh);
#ifdef __cplusplus
}
#endif
#endif
