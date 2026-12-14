#include "ximage_native.h"
#include <assert.h>
#include <math.h>
#include <string.h>
#include <stdio.h>
int main(void) {
 unsigned char source[18]={255,0,0, 0,255,0, 9,9,9, 0,0,255, 255,255,255, 9,9,9};
 unsigned char result[27]; memset(result,77,sizeof(result));
 assert(ximage_perspective(source,sizeof(source),2,2,9,0,0,1,0,1,1,0,1,result,sizeof(result),3,3)==0);
 assert(result[0]==255 && result[1]==0 && result[2]==0);
 assert(result[12]==128 && result[13]==128 && result[14]==128);
 memset(result,77,sizeof(result));
 assert(ximage_perspective(source,sizeof(source),2,2,9,0,0,1,1,1,0,0,1,result,sizeof(result),3,3)==-1);
 for(size_t i=0;i<sizeof(result);++i) assert(result[i]==77);
 assert(ximage_perspective(source,sizeof(source),2,2,9,NAN,0,1,0,1,1,0,1,result,sizeof(result),3,3)==-1);
 assert(ximage_perspective(source,14,2,2,9,0,0,1,0,1,1,0,1,result,sizeof(result),3,3)==-1);
 assert(ximage_perspective(source,sizeof(source),2,2,9,0,0,1,0,1,1,0,1,source,sizeof(source),2,2)==-1);
 puts("ximage perspective ok"); return 0;
}
