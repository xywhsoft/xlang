#ifndef XBOT_OCR_MEMORY_H
#define XBOT_OCR_MEMORY_H
#include <stddef.h>
#include "xbot_ocr_detect.h"
typedef struct XbotOcrEngine XbotOcrEngine;
typedef struct XbotOcrResult XbotOcrResult;
/* Model paths, dictionary and DLL are explicit UTF-8 paths. Engine is owned by
 * caller and may not be used concurrently. The fixed model ABI is PP-OCRv4
 * detector/recognizer and PP-OCRv2 mobile classifier with 6625 classes. */
XbotOcrEngine *xbot_ocr_engine_open(const char *dll,const char *det,const char *cls,const char *rec,const char *dict,char *error,size_t cap);
void xbot_ocr_engine_close(XbotOcrEngine *engine);
/* Borrowed RGB8 with row stride. The result and its strings are owned by the
 * caller. Errors return NULL; empty successful results are non-NULL. */
XbotOcrResult *xbot_ocr_engine_rgb(XbotOcrEngine *engine,const void *pixels,size_t size,int width,int height,int stride,char *error,size_t cap);
void xbot_ocr_result_close(XbotOcrResult *result);
size_t xbot_ocr_result_count(const XbotOcrResult *result);
const char *xbot_ocr_result_text(const XbotOcrResult *result,size_t index);
double xbot_ocr_result_score(const XbotOcrResult *result,size_t index);
double xbot_ocr_result_point(const XbotOcrResult *result,size_t index,int point,int axis);
#endif
