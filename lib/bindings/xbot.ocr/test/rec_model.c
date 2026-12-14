#include "xort_memory.h"
#include "xbot_ocr_ctc.h"
#include "xbot_ocr_charset.h"
#include "xrt.h"
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#define CHECK(x) do{if(!(x)){printf("rec model failure at %d: %s\n",__LINE__,error);goto fail;}}while(0)
int main(void) {
 float tensor[3*48*64]={0},*out=NULL,*probs=NULL;uint32_t *ids=NULL;int64_t dims[16];size_t count=0,rank=0,n=0,cap=16u*6625u,dict_size=0,required=0;double score;char error[512]={0},text[32];XOrtSession *s=NULL;XbotOcrCharset *charset=NULL;bytes dict=NULL;int rc=1;
 out=(float*)xrtMalloc(cap*sizeof(float));CHECK(out);
 s=xort_open_ex("release/win_x64/extlibs/onnxruntime/bin/onnxruntime.dll","release/win_x64/extlibs/rapidocr/models/ch_PP-OCRv4_rec_infer.onnx",error,sizeof(error));CHECK(s);
 CHECK(xort_run_ex(s,"x",tensor,sizeof tensor,1,3,48,64,"softmax_11.tmp_0",out,cap*sizeof(float),&count,dims,16,&rank,error,sizeof error)==0);
 CHECK(rank==3&&dims[0]==1&&dims[1]>0&&dims[2]==6625&&count==(size_t)dims[1]*6625u);
 ids=(uint32_t*)xrtMalloc((size_t)dims[1]*sizeof(*ids));probs=(float*)xrtMalloc((size_t)dims[1]*sizeof(*probs));CHECK(ids&&probs);
 CHECK(xbot_ocr_ctc_decode(out,count*sizeof(float),1,(size_t)dims[1],(size_t)dims[2],0,0,ids,probs,(size_t)dims[1],&n,&score)==0);
 dict=xrtFileReadAllLimit("release/win_x64/extlibs/rapidocr/models/ppocr_keys_v1.txt",4u*1024u*1024u,&dict_size);CHECK(dict);
 charset=xbot_ocr_charset_create(dict,dict_size,(size_t)dims[2]);CHECK(charset);
 CHECK(xbot_ocr_charset_text(charset,ids,n,text,sizeof(text),&required)==0&&required==1&&text[0]==0);
 printf("recognizer model, CTC and dictionary ok, time=%lld tokens=%llu\n",(long long)dims[1],(unsigned long long)n);rc=0;
fail:xbot_ocr_charset_close(charset);xrtFree(dict);xrtFree(ids);xrtFree(probs);xrtFree(out);xort_close(s);return rc;
}
