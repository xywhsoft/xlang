#include "xbot_ocr_memory.h"
#include "xbot_ocr_charset.h"
#include "xbot_ocr_ctc.h"
#include "xort_memory.h"
#include "ximage_native.h"
#include "ximage_tensor.h"
/* Public stb_image_resize2 native function; package exports xbuffer ownership. */
void *xstbir_resize(void *pixels,size_t length,int width,int height,int channels,int out_width,int out_height,int input_stride,int linear);
#include "xrt.h"
#include <math.h>
#include <stdint.h>
#include <string.h>
#define CLASSES 6625u
#define MAX_BOXES 256u
struct XbotOcrEngine { XOrtSession *det,*cls,*rec; XbotOcrCharset *charset; };
typedef struct Item { XbotOcrQuad quad; char *text; double score; } Item;
struct XbotOcrResult { size_t count; Item items[MAX_BOXES]; };
static void err(char *dst,size_t cap,const char *s){size_t n;if(!dst||!cap)return;n=strlen(s);if(n>=cap)n=cap-1;memcpy(dst,s,n);dst[n]=0;}
void xbot_ocr_engine_close(XbotOcrEngine *e){if(!e)return;xort_close(e->det);xort_close(e->cls);xort_close(e->rec);xbot_ocr_charset_close(e->charset);xrtFree(e);}
XbotOcrEngine *xbot_ocr_engine_open(const char *dll,const char *det,const char *cls,const char *rec,const char *dict,char *error,size_t cap){
 XbotOcrEngine *e;bytes data=NULL;size_t size=0;err(error,cap,"");if(!dll||!det||!cls||!rec||!dict){err(error,cap,"missing model path");return NULL;}
 e=(XbotOcrEngine*)xrtCalloc(1,sizeof(*e));if(!e){err(error,cap,"engine allocation failed");return NULL;}
 e->det=xort_open_ex(dll,det,error,cap);if(!e->det)goto fail;e->cls=xort_open_ex(dll,cls,error,cap);if(!e->cls)goto fail;e->rec=xort_open_ex(dll,rec,error,cap);if(!e->rec)goto fail;
 data=xrtFileReadAllLimit(dict,4u*1024u*1024u,&size);if(!data){err(error,cap,"dictionary read failed");goto fail;}
 e->charset=xbot_ocr_charset_create(data,size,CLASSES);xrtFree(data);data=NULL;if(!e->charset){err(error,cap,"invalid dictionary");goto fail;}return e;
fail:xrtFree(data);xbot_ocr_engine_close(e);return NULL;
}
void xbot_ocr_result_close(XbotOcrResult *r){size_t i;if(!r)return;for(i=0;i<r->count;i++)xrtFree(r->items[i].text);xrtFree(r);}
size_t xbot_ocr_result_count(const XbotOcrResult *r){return r?r->count:0;}
const char *xbot_ocr_result_text(const XbotOcrResult *r,size_t i){return r&&i<r->count?r->items[i].text:NULL;}
double xbot_ocr_result_score(const XbotOcrResult *r,size_t i){return r&&i<r->count?r->items[i].score:-1;}
double xbot_ocr_result_point(const XbotOcrResult *r,size_t i,int point,int axis){return r&&i<r->count&&point>=0&&point<4&&axis>=0&&axis<2?r->items[i].quad.xy[point*2+axis]:-1;}
/* Prepared data are byte-valued padded RGB followed by NCHW floats. */
static float *prepare(const unsigned char *rgb,int w,int h,int width,int height,int pad){
 void *scaled=NULL;unsigned char *packed=NULL;float *tensor=NULL;xbytesview v;size_t i,size=(size_t)width*height*3;
 if(pad<1||pad>width)return NULL;
 scaled=xstbir_resize((void*)rgb,(size_t)w*h*3,w,h,3,pad,height,0,1);if(!scaled)return NULL;
 v=xrtBufferView((xbuffer*)scaled);packed=(unsigned char*)xrtMalloc(size);tensor=(float*)xrtMalloc(size*sizeof(float));if(!packed||!tensor)goto fail;
 memset(packed,128,size);for(i=0;i<(size_t)height;i++)memcpy(packed+i*width*3,v.Data+i*pad*3,(size_t)pad*3);
 if(ximage_tensor_rgb(packed,size,width,height,width*3,tensor,size*sizeof(float),1,1.0/255.0,.5,.5,.5,.5,.5,.5)!=0)goto fail;
 xrtFree(packed);xrtBufferDestroy((xbuffer*)scaled);return tensor;
fail:xrtFree(packed);xrtFree(tensor);xrtBufferDestroy((xbuffer*)scaled);return NULL;
}
static int recognize(XbotOcrEngine *e,const unsigned char *src,size_t size,int w,int h,int stride,const XbotOcrQuad *quad,Item *item,char *error,size_t cap){
 double cwf=hypot(quad->xy[2]-quad->xy[0],quad->xy[3]-quad->xy[1]);double chf=hypot(quad->xy[6]-quad->xy[0],quad->xy[7]-quad->xy[1]);
 int cw=(int)(cwf+.5),ch=(int)(chf+.5),rw,tw,sw,rc=0;unsigned char *crop=NULL;float *tensor=NULL,*output=NULL,*probs=NULL,cls[2];uint32_t *indices=NULL;size_t count=0,rank=0,n=0,required=0,i;int64_t dims[16];double score;
 if(cw<2||ch<2||cw>16384||ch>16384||(size_t)cw*ch>67108864u/3){err(error,cap,"invalid crop dimensions");goto done;}
 crop=(unsigned char*)xrtMalloc((size_t)cw*ch*3);if(!crop){err(error,cap,"crop allocation failed");goto done;}
 if(ximage_perspective((void*)src,size,w,h,stride,quad->xy[0],quad->xy[1],quad->xy[2],quad->xy[3],quad->xy[4],quad->xy[5],quad->xy[6],quad->xy[7],crop,(size_t)cw*ch*3,cw,ch)){err(error,cap,"invalid crop geometry");goto done;}
 sw=(cw*48+ch-1)/ch;if(sw>192)sw=192;tensor=prepare(crop,cw,ch,192,48,sw);if(!tensor){err(error,cap,"classifier preprocess failed");goto done;}
 if(xort_run_ex(e->cls,"x",tensor,(size_t)192*48*3*sizeof(float),1,3,48,192,"save_infer_model/scale_0.tmp_1",cls,sizeof cls,&count,dims,16,&rank,error,cap))goto done;
 xrtFree(tensor);tensor=NULL;if(rank!=2||dims[0]!=1||dims[1]!=2||count!=2||!isfinite(cls[0])||!isfinite(cls[1])){err(error,cap,"invalid classifier output");goto done;}
 if(cls[1]>cls[0]&&cls[1]>=.9f){size_t pixels=(size_t)cw*ch;for(i=0;i<pixels/2;i++){unsigned char p[3];memcpy(p,crop+i*3,3);memcpy(crop+i*3,crop+(pixels-1-i)*3,3);memcpy(crop+(pixels-1-i)*3,p,3);}}
 rw=(cw*48+ch-1)/ch;if(rw>2048)rw=2048;tw=rw<320?320:rw;tensor=prepare(crop,cw,ch,tw,48,rw);if(!tensor){err(error,cap,"recognizer preprocess failed");goto done;}
 /* An output width of <=2048 produces at most 512 timesteps for this model. */
 output=(float*)xrtMalloc((size_t)512*CLASSES*sizeof(float));if(!output){err(error,cap,"recognizer output allocation failed");goto done;}
 if(xort_run_ex(e->rec,"x",tensor,(size_t)tw*48*3*sizeof(float),1,3,48,tw,"softmax_11.tmp_0",output,(size_t)512*CLASSES*sizeof(float),&count,dims,16,&rank,error,cap))goto done;
 if(rank!=3||dims[0]!=1||dims[1]<1||dims[1]>512||dims[2]!=CLASSES||count!=(size_t)dims[1]*CLASSES){err(error,cap,"invalid recognizer output");goto done;}
 indices=(uint32_t*)xrtMalloc((size_t)dims[1]*sizeof(*indices));probs=(float*)xrtMalloc((size_t)dims[1]*sizeof(*probs));if(!indices||!probs){err(error,cap,"decode allocation failed");goto done;}
 if(xbot_ocr_ctc_decode(output,count*sizeof(float),1,(size_t)dims[1],CLASSES,0,0,indices,probs,(size_t)dims[1],&n,&score)){err(error,cap,"invalid recognizer probabilities");goto done;}
 if(xbot_ocr_charset_text(e->charset,indices,n,NULL,0,&required)!=-2||!required){err(error,cap,"invalid decoded text");goto done;}
 item->text=(char*)xrtMalloc(required);if(!item->text){err(error,cap,"text allocation failed");goto done;}
 if(xbot_ocr_charset_text(e->charset,indices,n,item->text,required,&required)){xrtFree(item->text);item->text=NULL;err(error,cap,"text mapping failed");goto done;}
 item->quad=*quad;item->score=score;rc=1;
done:xrtFree(crop);xrtFree(tensor);xrtFree(output);xrtFree(indices);xrtFree(probs);return rc;
}
XbotOcrResult *xbot_ocr_engine_rgb(XbotOcrEngine *e,const void *data,size_t size,int w,int h,int stride,char *error,size_t cap){
 unsigned char *packed=NULL;float *tensor=NULL,*map=NULL;XbotOcrResult *result=NULL;XbotOcrQuad boxes[MAX_BOXES];size_t y,count=0,rank=0,nb=0,i;int64_t dims[16];int dw,dh;double scale;
 err(error,cap,"");if(!e||!data||w<2||h<2||w>16384||h>16384||stride<w*3||(size_t)h>67108864u/((size_t)w*3)||size<(size_t)w*3||(size_t)(h-1)>(size-(size_t)w*3)/(size_t)stride){err(error,cap,"invalid RGB frame");return NULL;}
 packed=(unsigned char*)xrtMalloc((size_t)w*h*3);if(!packed){err(error,cap,"frame allocation failed");goto fail;}for(y=0;y<(size_t)h;y++)memcpy(packed+y*w*3,(const unsigned char*)data+y*(size_t)stride,(size_t)w*3);
 scale=(w>h?w:h)>960?960.0/(w>h?w:h):1.0;dw=(int)((w*scale+16)/32)*32;dh=(int)((h*scale+16)/32)*32;if(dw<32)dw=32;if(dh<32)dh=32;
 tensor=prepare(packed,w,h,dw,dh,dw);map=(float*)xrtMalloc((size_t)dw*dh*sizeof(float));if(!tensor||!map){err(error,cap,"detector preprocess allocation failed");goto fail;}
 if(xort_run_ex(e->det,"x",tensor,(size_t)dw*dh*3*sizeof(float),1,3,dh,dw,"sigmoid_0.tmp_0",map,(size_t)dw*dh*sizeof(float),&count,dims,16,&rank,error,cap))goto fail;
 if(rank!=4||dims[0]!=1||dims[1]!=1||dims[2]!=dh||dims[3]!=dw||count!=(size_t)dw*dh){err(error,cap,"invalid detector output");goto fail;}
 if(xbot_ocr_detect(map,count*sizeof(float),dw,dh,w,h,.3,.5,1.6,3,boxes,MAX_BOXES,&nb)){err(error,cap,"detector postprocess failed");goto fail;}
 result=(XbotOcrResult*)xrtCalloc(1,sizeof(*result));if(!result){err(error,cap,"result allocation failed");goto fail;}
 for(i=0;i<nb;i++){if(!recognize(e,packed,(size_t)w*h*3,w,h,w*3,&boxes[i],&result->items[result->count],error,cap))goto fail;result->count++;}
 xrtFree(packed);xrtFree(tensor);xrtFree(map);return result;
fail:xrtFree(packed);xrtFree(tensor);xrtFree(map);xbot_ocr_result_close(result);return NULL;
}
