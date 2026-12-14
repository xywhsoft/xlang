#include "xbot_ocr_detect.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#define CHECK(v) do{if(!(v)){printf("detect test failed at %d\n",__LINE__);return 1;}}while(0)
int main(void){float m[20*12]={0};XbotOcrQuad q[8];size_t n=0;int x,y;memset(q,0,sizeof q);
 CHECK(xbot_ocr_detect(m,sizeof m,20,12,200,120,.3,.5,1.6,2,q,8,&n)==0&&n==0);
 for(y=3;y<7;y++)for(x=4;x<14;x++)m[y*20+x]=.9f;
 CHECK(xbot_ocr_detect(m,sizeof m,20,12,200,120,.3,.5,1.6,2,q,8,&n)==0&&n==1);
 CHECK(q[0].xy[0]>=0&&q[0].xy[2]>q[0].xy[0]&&q[0].xy[5]>q[0].xy[1]&&q[0].score>.89);
 q[0].xy[0]=999;CHECK(xbot_ocr_detect(m,sizeof m,20,12,200,120,.3,.5,1.6,2,q,0,&n)==-2&&n==1&&q[0].xy[0]==999);
 m[0]=NAN;CHECK(xbot_ocr_detect(m,sizeof m,20,12,200,120,.3,.5,1.6,2,q,8,&n)==-1&&q[0].xy[0]==999);
 puts("detect memory postprocess ok");return 0;}
