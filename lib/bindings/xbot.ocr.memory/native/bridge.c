#include "xbot_ocr_memory.h"
void *xbot_ocr_xl_open(const char *dll,const char *det,const char *cls,const char *rec,const char *dict,void *error,size_t cap){return xbot_ocr_engine_open(dll,det,cls,rec,dict,(char*)error,cap);}
void xbot_ocr_xl_close(void *engine){xbot_ocr_engine_close((XbotOcrEngine*)engine);}
void *xbot_ocr_xl_rgb(void *engine,void *pixels,size_t size,int width,int height,int stride,void *error,size_t cap){return xbot_ocr_engine_rgb((XbotOcrEngine*)engine,pixels,size,width,height,stride,(char*)error,cap);}
void xbot_ocr_xl_result_close(void *r){xbot_ocr_result_close((XbotOcrResult*)r);}
size_t xbot_ocr_xl_count(void *r){return xbot_ocr_result_count((XbotOcrResult*)r);}
const char *xbot_ocr_xl_text(void *r,size_t i){return xbot_ocr_result_text((XbotOcrResult*)r,i);}
double xbot_ocr_xl_score(void *r,size_t i){return xbot_ocr_result_score((XbotOcrResult*)r,i);}
double xbot_ocr_xl_point(void *r,size_t i,int p,int a){return xbot_ocr_result_point((XbotOcrResult*)r,i,p,a);}
const char *xbot_ocr_xl_error(void *error){return error?(const char*)error:"unknown OCR error";}
