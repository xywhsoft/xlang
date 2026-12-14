#include "xort_memory.h"
#include "xbot_ocr_detect.h"
#include "ximage_tensor.h"
#include "stb_image_native.h"
#include "stb_image_resize2_native.h"
#include "xrt.h"
#include <stdio.h>
#define CHECK(v) do{if(!(v)){printf("detect fixture failure line %d: %s\n",__LINE__,error);goto done;}}while(0)
int main(void){char error[512]={0};bytes encoded=NULL;void *image=NULL,*resized=NULL;float *tensor=NULL,*output=NULL;XOrtSession *session=NULL;size_t encodedsize=0,count=0,rank=0,n=0,i;int64_t dims[16];XbotOcrQuad boxes[256];xbytesview v;int w,h,dw=800,dh=192,rc=1;
 encoded=xrtFileReadAllLimit("lib/bindings/xbot.ocr/test/fixtures/hello.png",4u*1024u*1024u,&encodedsize);CHECK(encoded);image=xstbi_load_memory(encoded,encodedsize,3,0);CHECK(image);w=xstbi_image_width(image);h=xstbi_image_height(image);
 resized=xstbir_resize(xstbi_image_data(image),xstbi_image_byte_size(image),w,h,3,dw,dh,0,1);CHECK(resized);v=xrtBufferView((xbuffer*)resized);
 tensor=(float*)xrtMalloc((size_t)dw*dh*3*sizeof(float));output=(float*)xrtMalloc((size_t)dw*dh*sizeof(float));CHECK(tensor&&output);
 CHECK(ximage_tensor_rgb((void*)v.Data,v.Size,dw,dh,dw*3,tensor,(size_t)dw*dh*3*sizeof(float),1,1.0/255.0,.5,.5,.5,.5,.5,.5)==0);
 session=xort_open_ex("release/win_x64/extlibs/onnxruntime/bin/onnxruntime.dll","release/win_x64/extlibs/rapidocr/models/ch_PP-OCRv4_det_infer.onnx",error,sizeof error);CHECK(session);
 CHECK(xort_run_ex(session,"x",tensor,(size_t)dw*dh*3*sizeof(float),1,3,dh,dw,"sigmoid_0.tmp_0",output,(size_t)dw*dh*sizeof(float),&count,dims,16,&rank,error,sizeof error)==0);
 CHECK(rank==4&&dims[0]==1&&dims[1]==1&&dims[2]==dh&&dims[3]==dw&&count==(size_t)dw*dh);
 CHECK(xbot_ocr_detect(output,count*sizeof(float),dw,dh,w,h,.3,.5,1.6,3,boxes,256,&n)==0);CHECK(n>0);
 printf("memory detector fixture boxes=%llu\n",(unsigned long long)n);for(i=0;i<n;i++)printf("box %llu: %.1f %.1f %.1f %.1f score %.3f\n",(unsigned long long)i,boxes[i].xy[0],boxes[i].xy[1],boxes[i].xy[4],boxes[i].xy[5],boxes[i].score);rc=0;
done:xrtFree(encoded);if(image)xstbi_image_release(image);if(resized)xrtBufferDestroy((xbuffer*)resized);xrtFree(tensor);xrtFree(output);xort_close(session);return rc;}
