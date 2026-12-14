#include "xbot_ocr_ctc.h"
#include <stdio.h>
#include <math.h>
#include <string.h>
#define CHECK(v) do{if(!(v)){printf("CTC failure at line %d\n",__LINE__);return 1;}}while(0)
int main(void){
 float input[]={.1f,.8f,.1f, .1f,.8f,.1f, .9f,.05f,.05f, .1f,.7f,.2f, .1f,.2f,.7f,
                .9f,.05f,.05f, .9f,.05f,.05f, .9f,.05f,.05f, .9f,.05f,.05f, .9f,.05f,.05f};
 unsigned char unaligned[sizeof(input)+1];uint32_t ids[5]={99,99,99,99,99};float probs[5]={0};size_t n=99;double score=-1;
 memcpy(unaligned+1,input,sizeof input);
 CHECK(xbot_ocr_ctc_decode(unaligned+1,sizeof input,2,5,3,0,0,ids,probs,5,&n,&score)==0);
 CHECK(n==3&&ids[0]==1&&ids[1]==1&&ids[2]==2&&fabs(score-(.8+.7+.7)/3)<0.00001);
 ids[0]=99; n=0; CHECK(xbot_ocr_ctc_decode(input,sizeof input,2,5,3,0,0,ids,probs,1,&n,&score)==-2&&n==3&&ids[0]==99);
 CHECK(xbot_ocr_ctc_decode(input,sizeof input,2,5,3,1,0,NULL,NULL,0,&n,&score)==0&&n==0&&score==0);
 CHECK(xbot_ocr_ctc_decode(input,sizeof input-1,2,5,3,0,0,ids,probs,5,&n,&score)==-1);
 input[0]=NAN;ids[0]=99;CHECK(xbot_ocr_ctc_decode(input,sizeof input,2,5,3,0,0,ids,probs,5,&n,&score)==-1&&ids[0]==99);
 input[0]=.1f;CHECK(xbot_ocr_ctc_decode(input,sizeof input,2,5,3,0,0,(uint32_t*)input,probs,5,&n,&score)==-1);
 puts("ctc memory decode ok");return 0;
}
