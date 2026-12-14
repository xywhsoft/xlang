#include "ximage_tensor.h"
#include <assert.h>
#include <math.h>
#include <string.h>
#include <stdio.h>
int main(void) {
 unsigned char rgb[8]={255,128,0,1,2,3,99,99}; float out[6];
 assert(ximage_tensor_rgb(rgb,sizeof rgb,2,1,8,out,sizeof out,1,1.0/255.0,0.5,0.5,0.5,0.5,0.5,0.5)==0);
 assert(fabs(out[0]+1.0f)<1e-6 && fabs(out[2]-(128.0f/255*2-1))<1e-6 && fabs(out[4]-1.0f)<1e-6);
 memset(out,0x55,sizeof out);
 assert(ximage_tensor_rgb(rgb,sizeof rgb,2,1,8,out,sizeof out,0,1,0,0,0,0,1,1)==-1);
 for(size_t i=0;i<sizeof out;i++) assert(((unsigned char*)out)[i]==0x55);
 assert(ximage_tensor_rgb(rgb,sizeof rgb,2,1,8,rgb,sizeof rgb,0,1,0,0,0,1,1,1)==-1);
 puts("ximage tensor ok"); return 0;
}
