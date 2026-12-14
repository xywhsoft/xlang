#include <stddef.h>
#include <string.h>
#include <stdio.h>
int ximage_rgba_to_rgb(void *,size_t,int,int,int,void *,size_t,int);
#define CHECK(x) do { if (!(x)) { printf("rgba failure at %d\n",__LINE__); return 1; } } while(0)
int main(void) {
 unsigned char src[]={255,0,0,255,0,255,0,128,1,2,3,4,0,0,255,0,255,255,255,255};
 unsigned char out[12],before[12];
 memset(out,0xa5,sizeof out); memcpy(before,out,sizeof out);
 CHECK(ximage_rgba_to_rgb(src,sizeof src,2,2,12,out,sizeof out,0xffffff)==0);
 {unsigned char expected[]={255,0,0,127,255,127,255,255,255,255,255,255};CHECK(memcmp(out,expected,sizeof out)==0);}
 memcpy(out,before,sizeof out);
 CHECK(ximage_rgba_to_rgb(src,sizeof src-1,2,2,12,out,sizeof out,0xffffff)!=0);
 CHECK(memcmp(out,before,sizeof out)==0);
 CHECK(ximage_rgba_to_rgb(src,sizeof src,2,2,7,out,sizeof out,0xffffff)!=0);
 CHECK(ximage_rgba_to_rgb(src,sizeof src,2,2,12,src,sizeof src,0xffffff)!=0);
 CHECK(memcmp(out,before,sizeof out)==0);
 puts("ximage rgba ok");return 0;
}
