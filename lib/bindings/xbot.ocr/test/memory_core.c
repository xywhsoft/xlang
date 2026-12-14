#include "xbot_ocr_memory.h"
#include "stb_image_native.h"
#include "xrt.h"
#include <stdio.h>
#include <string.h>
#define CHECK(v) do{if(!(v)){printf("memory OCR failure at %d: %s\n",__LINE__,error);goto done;}}while(0)
int main(void){char error[512]={0};XbotOcrEngine *e=NULL;XbotOcrResult *r=NULL;bytes input=NULL;void *img=NULL;size_t size=0,i;int rc=1,w,h;
 e=xbot_ocr_engine_open("release/win_x64/extlibs/onnxruntime/bin/onnxruntime.dll","release/win_x64/extlibs/rapidocr/models/ch_PP-OCRv4_det_infer.onnx","release/win_x64/extlibs/rapidocr/models/ch_ppocr_mobile_v2.0_cls_infer.onnx","release/win_x64/extlibs/rapidocr/models/ch_PP-OCRv4_rec_infer.onnx","release/win_x64/extlibs/rapidocr/models/ppocr_keys_v1.txt",error,sizeof error);CHECK(e);
 input=xrtFileReadAllLimit("lib/bindings/xbot.ocr/test/fixtures/hello.png",4u*1024u*1024u,&size);CHECK(input);img=xstbi_load_memory(input,size,3,0);CHECK(img);w=xstbi_image_width(img);h=xstbi_image_height(img);
 r=xbot_ocr_engine_rgb(e,xstbi_image_data(img),xstbi_image_byte_size(img),w,h,w*3,error,sizeof error);CHECK(r);CHECK(xbot_ocr_result_count(r)>0);
 for(i=0;i<xbot_ocr_result_count(r);i++){const char *text=xbot_ocr_result_text(r,i);printf("box %llu: %s %.3f\n",(unsigned long long)i,text,xbot_ocr_result_score(r,i));if(strstr(text,"HELLO")&&strstr(text,"123"))break;}CHECK(i<xbot_ocr_result_count(r));
 xbot_ocr_result_close(r);r=NULL;xstbi_image_release(img);img=NULL;xrtFree(input);input=NULL;
 input=xrtFileReadAllLimit("lib/bindings/xbot.ocr/test/fixtures/blank.png",4u*1024u*1024u,&size);CHECK(input);img=xstbi_load_memory(input,size,3,0);CHECK(img);w=xstbi_image_width(img);h=xstbi_image_height(img);
 r=xbot_ocr_engine_rgb(e,xstbi_image_data(img),xstbi_image_byte_size(img),w,h,w*3,error,sizeof error);CHECK(r&&xbot_ocr_result_count(r)==0);xbot_ocr_result_close(r);r=NULL;
 CHECK(!xbot_ocr_engine_rgb(e,xstbi_image_data(img),1,w,h,w*3,error,sizeof error)&&error[0]);puts("memory core fixture and blank ok");rc=0;
done:xbot_ocr_result_close(r);xbot_ocr_engine_close(e);if(img)xstbi_image_release(img);xrtFree(input);return rc;}
