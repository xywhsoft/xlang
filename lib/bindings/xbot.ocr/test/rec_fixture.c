#include "xort_memory.h"
#include "xbot_ocr_ctc.h"
#include "xbot_ocr_detect.h"
#include "ximage_native.h"
#include <math.h>
#include "xbot_ocr_charset.h"
#include "ximage_tensor.h"
#include "stb_image_native.h"
#include "stb_image_resize2_native.h"
#include "xrt.h"
#include <stdio.h>
#include <string.h>
#define CHECK(x) do{if(!(x)){printf("rec fixture failure at %d: %s\n",__LINE__,error);goto done;}}while(0)
int main(void){
 char error[512]={0},text[256];size_t srcsize=0,dictsize=0,count=0,rank=0,n=0,required=0,i;bytes file=NULL,dict=NULL;void *image=NULL,*scaled=NULL;XOrtSession *session=NULL;XbotOcrCharset *charset=NULL;
 unsigned char *pixels,*crop=NULL,*padded=NULL;float *tensor=NULL,*out=NULL,*probs=NULL;uint32_t *indices=NULL;int64_t dims[16];double score;int rc=1,w,h,cw,ch,tw,rw; xbytesview view; XbotOcrQuad boxes[256]; size_t nb=0; float *dt=NULL,*dp=NULL; void *detimage=NULL; XOrtSession *det=NULL,*cls=NULL;
 file=xrtFileReadAllLimit("lib/bindings/xbot.ocr/test/fixtures/hello.png",4u*1024u*1024u,&srcsize);CHECK(file);
 image=xstbi_load_memory(file,srcsize,3,0);CHECK(image);w=xstbi_image_width(image);h=xstbi_image_height(image);CHECK(w>=450&&h>=128&&xstbi_image_channels(image)==3);
 pixels=(unsigned char*)xstbi_image_data(image);
 detimage=xstbir_resize(pixels,xstbi_image_byte_size(image),w,h,3,800,192,0,1);CHECK(detimage);view=xrtBufferView((xbuffer*)detimage);
 dt=(float*)xrtMalloc((size_t)800*192*3*sizeof(float));dp=(float*)xrtMalloc((size_t)800*192*sizeof(float));CHECK(dt&&dp);
 CHECK(ximage_tensor_rgb((void*)view.Data,view.Size,800,192,2400,dt,(size_t)800*192*3*sizeof(float),1,1.0/255.0,.5,.5,.5,.5,.5,.5)==0);
 det=xort_open_ex("release/win_x64/extlibs/onnxruntime/bin/onnxruntime.dll","release/win_x64/extlibs/rapidocr/models/ch_PP-OCRv4_det_infer.onnx",error,sizeof error);CHECK(det);
 CHECK(xort_run_ex(det,"x",dt,(size_t)800*192*3*sizeof(float),1,3,192,800,"sigmoid_0.tmp_0",dp,(size_t)800*192*sizeof(float),&count,dims,16,&rank,error,sizeof error)==0);
 CHECK(rank==4&&dims[0]==1&&dims[1]==1&&dims[2]==192&&dims[3]==800);
 CHECK(xbot_ocr_detect(dp,count*sizeof(float),800,192,w,h,.3,.5,1.6,3,boxes,256,&nb)==0&&nb==1);
 cw=(int)(hypot(boxes[0].xy[2]-boxes[0].xy[0],boxes[0].xy[3]-boxes[0].xy[1])+0.5);ch=(int)(hypot(boxes[0].xy[6]-boxes[0].xy[0],boxes[0].xy[7]-boxes[0].xy[1])+0.5);CHECK(cw>=2&&ch>=2);
 crop=(unsigned char*)xrtMalloc((size_t)cw*ch*3);CHECK(crop);
 CHECK(ximage_perspective(pixels,xstbi_image_byte_size(image),w,h,w*3,boxes[0].xy[0],boxes[0].xy[1],boxes[0].xy[2],boxes[0].xy[3],boxes[0].xy[4],boxes[0].xy[5],boxes[0].xy[6],boxes[0].xy[7],crop,(size_t)cw*ch*3,cw,ch)==0);
 {int sw=(cw*48+ch-1)/ch;float probabilities[2],*ct=NULL;unsigned char *cp=NULL;void *cs=NULL;size_t cn=0,cr=0;int64_t cd[16];
  if(sw>192)sw=192;cs=xstbir_resize(crop,(size_t)cw*ch*3,cw,ch,3,sw,48,0,1);CHECK(cs);view=xrtBufferView((xbuffer*)cs);
  cp=(unsigned char*)xrtMalloc((size_t)192*48*3);ct=(float*)xrtMalloc((size_t)192*48*3*sizeof(float));if(!cp||!ct){xrtFree(cp);xrtFree(ct);xrtBufferDestroy((xbuffer*)cs);goto done;}
  memset(cp,128,(size_t)192*48*3);for(i=0;i<48;i++)memcpy(cp+i*192*3,view.Data+i*sw*3,(size_t)sw*3);
  if(ximage_tensor_rgb(cp,(size_t)192*48*3,192,48,192*3,ct,(size_t)192*48*3*sizeof(float),1,1.0/255.0,.5,.5,.5,.5,.5,.5)!=0){xrtFree(cp);xrtFree(ct);xrtBufferDestroy((xbuffer*)cs);goto done;}
  cls=xort_open_ex("release/win_x64/extlibs/onnxruntime/bin/onnxruntime.dll","release/win_x64/extlibs/rapidocr/models/ch_ppocr_mobile_v2.0_cls_infer.onnx",error,sizeof error);
  if(!cls||xort_run_ex(cls,"x",ct,(size_t)192*48*3*sizeof(float),1,3,48,192,"save_infer_model/scale_0.tmp_1",probabilities,sizeof probabilities,&cn,cd,16,&cr,error,sizeof error)!=0){xrtFree(cp);xrtFree(ct);xrtBufferDestroy((xbuffer*)cs);goto done;}
  xrtFree(cp);xrtFree(ct);xrtBufferDestroy((xbuffer*)cs);CHECK(cr==2&&cd[0]==1&&cd[1]==2&&cn==2);
  if(probabilities[1]>probabilities[0]&&probabilities[1]>=.9f){size_t np=(size_t)cw*ch,k;for(k=0;k<np/2;k++){unsigned char a[3];memcpy(a,crop+k*3,3);memcpy(crop+k*3,crop+(np-1-k)*3,3);memcpy(crop+(np-1-k)*3,a,3);}}
 }
 rw=(cw*48+ch-1)/ch;tw=rw<320?320:rw;CHECK(tw<=2048);
 scaled=xstbir_resize(crop,(size_t)cw*ch*3,cw,ch,3,rw,48,0,1);CHECK(scaled);view=xrtBufferView((xbuffer*)scaled);CHECK(view.Size==(size_t)rw*48*3);
 padded=(unsigned char*)xrtMalloc((size_t)tw*48*3);tensor=(float*)xrtMalloc((size_t)tw*48*3*sizeof(float));CHECK(padded&&tensor);
 memset(padded,128,(size_t)tw*48*3);for(i=0;i<48;i++)memcpy(padded+i*tw*3,view.Data+i*rw*3,(size_t)rw*3);
 CHECK(ximage_tensor_rgb(padded,(size_t)tw*48*3,tw,48,tw*3,tensor,(size_t)tw*48*3*sizeof(float),1,1.0/255.0,.5,.5,.5,.5,.5,.5)==0);
 session=xort_open_ex("release/win_x64/extlibs/onnxruntime/bin/onnxruntime.dll","release/win_x64/extlibs/rapidocr/models/ch_PP-OCRv4_rec_infer.onnx",error,sizeof error);CHECK(session);
 out=(float*)xrtMalloc((size_t)80*6625*sizeof(float));CHECK(out);
 CHECK(xort_run_ex(session,"x",tensor,(size_t)tw*48*3*sizeof(float),1,3,48,tw,"softmax_11.tmp_0",out,(size_t)80*6625*sizeof(float),&count,dims,16,&rank,error,sizeof error)==0);
 CHECK(rank==3&&dims[0]==1&&dims[1]>0&&dims[1]<=80&&dims[2]==6625);indices=(uint32_t*)xrtMalloc((size_t)dims[1]*sizeof(*indices));probs=(float*)xrtMalloc((size_t)dims[1]*sizeof(*probs));CHECK(indices&&probs);
 CHECK(xbot_ocr_ctc_decode(out,count*sizeof(float),1,(size_t)dims[1],6625,0,0,indices,probs,(size_t)dims[1],&n,&score)==0);
 dict=xrtFileReadAllLimit("release/win_x64/extlibs/rapidocr/models/ppocr_keys_v1.txt",4u*1024u*1024u,&dictsize);CHECK(dict);charset=xbot_ocr_charset_create(dict,dictsize,6625);CHECK(charset);
 CHECK(xbot_ocr_charset_text(charset,indices,n,text,sizeof text,&required)==0);printf("memory recognizer fixture: %s (%.3f)\n",text,score);CHECK(strstr(text,"HELLO")&&strstr(text,"123"));rc=0;
done:xort_close(cls);xort_close(det);if(detimage)xrtBufferDestroy((xbuffer*)detimage);xrtFree(dt);xrtFree(dp);xrtFree(file);xrtFree(dict);xstbi_image_release(image);if(scaled)xrtBufferDestroy((xbuffer*)scaled);xrtFree(crop);xrtFree(padded);xrtFree(tensor);xrtFree(out);xrtFree(probs);xrtFree(indices);xbot_ocr_charset_close(charset);xort_close(session);return rc;
}
