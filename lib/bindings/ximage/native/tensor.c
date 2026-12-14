#include <stddef.h>
#include <stdint.h>
#include <math.h>
#include <string.h>
#include <float.h>

/* Convert RGB8 HWC to tightly packed float32 NCHW; alpha already removed.
 * Input and output must not overlap. Output remains unchanged on validation
 * error. byte output is deliberately written via memcpy (no alignment ABI). */
int ximage_tensor_rgb(void *source, size_t source_size, int width, int height,
                      int stride, void *output, size_t output_size, int bgr,
                      double scale, double mean0, double mean1, double mean2,
                      double std0, double std1, double std2)
{
    const unsigned char *src=(const unsigned char*)source;
    unsigned char *dst=(unsigned char*)output;
    double means[3]={mean0,mean1,mean2}, stds[3]={std0,std1,std2};
    size_t span, pixels, need, x,y,c;
    if(!src||!dst||width<=0||height<=0||width>16384||height>16384||stride<width*3||(bgr!=0&&bgr!=1)||!isfinite(scale)) return -1;
    for(c=0;c<3;c++) {
        double lo,hi;
        if(!isfinite(means[c])||!isfinite(stds[c])||stds[c]==0) return -1;
        lo=(0.0*scale-means[c])/stds[c]; hi=(255.0*scale-means[c])/stds[c];
        if(!isfinite(lo)||!isfinite(hi)||fabs(lo)>FLT_MAX||fabs(hi)>FLT_MAX) return -1;
    }
    if((size_t)(height-1)>(SIZE_MAX-(size_t)width*3)/(size_t)stride) return -1;
    span=(size_t)(height-1)*(size_t)stride+(size_t)width*3;
    if((size_t)height>SIZE_MAX/(size_t)width) return -1;
    pixels=(size_t)width*(size_t)height;
    if(pixels>67108864u/3u||pixels>SIZE_MAX/(3u*sizeof(float))) return -1;
    need=pixels*3u*sizeof(float);
    if(source_size<span||output_size<need||(uintptr_t)src>UINTPTR_MAX-span||(uintptr_t)dst>UINTPTR_MAX-need) return -1;
    if((uintptr_t)src<(uintptr_t)dst+need && (uintptr_t)dst<(uintptr_t)src+span) return -1;
    for(y=0;y<(size_t)height;y++) for(x=0;x<(size_t)width;x++) for(c=0;c<3;c++) {
        size_t channel=bgr?2-c:c;
        double v=((double)src[y*(size_t)stride+x*3+channel]*scale-means[c])/stds[c];
        float result=(float)v;
        memcpy(dst+(c*pixels+y*(size_t)width+x)*sizeof(float), &result, sizeof(result));
    }
    return 0;
}
