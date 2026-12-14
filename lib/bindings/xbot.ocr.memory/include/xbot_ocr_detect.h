#ifndef XBOT_OCR_DETECT_H
#define XBOT_OCR_DETECT_H
#include <stddef.h>
typedef struct XbotOcrQuad { double xy[8]; double score; } XbotOcrQuad;
/* Float32 probability map is borrowed, need not be aligned. Independent output
 * array; count receives required boxes on -2, -1 denotes invalid input, -3
 * denotes resource/work limit. On failure output array is unchanged. */
int xbot_ocr_detect(const void *map,size_t bytes,int map_w,int map_h,int image_w,int image_h,
                    double threshold,double box_threshold,double unclip,int min_size,
                    XbotOcrQuad *boxes,size_t capacity,size_t *count);
#endif
