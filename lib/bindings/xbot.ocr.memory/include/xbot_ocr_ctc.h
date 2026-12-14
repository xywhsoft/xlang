#ifndef XBOT_OCR_CTC_H
#define XBOT_OCR_CTC_H
#include <stddef.h>
#include <stdint.h>
/* Input is [batch,time,classes] float32 probabilities. Input may be
 * unaligned. Output arrays are caller-owned and must not overlap input or
 * one another. Input is fully validated before any output is written.
 * Return -2 for insufficient output capacity, with required count; -1 for
 * invalid data. When count is zero, score is zero. */
int xbot_ocr_ctc_decode(const void *data, size_t bytes, size_t batch, size_t time,
                        size_t classes, size_t batch_index, size_t blank,
                        uint32_t *indices, float *probabilities, size_t capacity,
                        size_t *count, double *score);
#endif
