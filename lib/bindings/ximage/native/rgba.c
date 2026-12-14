#include <stddef.h>
#include <stdint.h>
/* RGBA -> packed RGB, composited over an explicit background. Borrowed
 * buffers cannot overlap; invalid input leaves output unchanged. */
int ximage_rgba_to_rgb(void *input,size_t size,int w,int h,int stride,void *output,size_t outsize,int background)
{
 const unsigned char *src=(const unsigned char*)input; unsigned char *dst=(unsigned char*)output;
 size_t span,need,x,y,c; unsigned char bg[3];
 if(!src||!dst||w<=0||h<=0||w>16384||h>16384||stride<w*4||background<0||background>0xffffff) return -1;
 if((size_t)(h-1)>(SIZE_MAX-(size_t)w*4)/(size_t)stride||(size_t)h>SIZE_MAX/(size_t)w) return -1;
 span=(size_t)(h-1)*(size_t)stride+(size_t)w*4;need=(size_t)w*(size_t)h*3;
 if(need>67108864u||size<span||outsize<need||(uintptr_t)src>UINTPTR_MAX-span||(uintptr_t)dst>UINTPTR_MAX-need) return -1;
 if((uintptr_t)src<(uintptr_t)dst+need&&(uintptr_t)dst<(uintptr_t)src+span) return -1;
 bg[0]=(unsigned char)(background>>16);bg[1]=(unsigned char)(background>>8);bg[2]=(unsigned char)background;
 for(y=0;y<(size_t)h;y++) for(x=0;x<(size_t)w;x++) {const unsigned char *p=src+y*(size_t)stride+x*4;unsigned a=p[3];for(c=0;c<3;c++)dst[(y*(size_t)w+x)*3+c]=(unsigned char)(((unsigned)p[c]*a+(unsigned)bg[c]*(255-a)+127)/255);}
 return 0;
}
