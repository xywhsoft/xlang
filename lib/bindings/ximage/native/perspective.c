#include "ximage_native.h"
#include <stdint.h>
#include <math.h>
#include <stddef.h>

static double cross(double ax,double ay,double bx,double by,double cx,double cy)
{ return (bx-ax)*(cy-by)-(by-ay)*(cx-bx); }
int ximage_perspective(void *source,size_t source_size,int sw,int sh,int stride,
                       double x0,double y0,double x1,double y1,double x2,double y2,double x3,double y3,
                       void *output,size_t output_size,int ow,int oh)
{
    const unsigned char *src=(const unsigned char*)source;
    unsigned char *dst=(unsigned char*)output;
    double xs[4]={x0,x1,x2,x3},ys[4]={y0,y1,y2,y3};
    double dx1=x1-x2, dx2=x3-x2, dx3=x0-x1+x2-x3;
    double dy1=y1-y2, dy2=y3-y2, dy3=y0-y1+y2-y3;
    double g=0,h=0,a,b,c,d,e,f,det,z[4],sign;
    size_t srcspan,outspan; int k,x,y;
    if(!src||!dst||sw<2||sh<2||ow<2||oh<2||sw>16384||sh>16384||ow>16384||oh>16384||stride<sw*3) return -1;
    if((size_t)(sh-1)>(SIZE_MAX-(size_t)sw*3)/(size_t)stride || (size_t)ow*(size_t)oh>67108864u/3u) return -1;
    srcspan=(size_t)(sh-1)*(size_t)stride+(size_t)sw*3; outspan=(size_t)ow*(size_t)oh*3;
    if(source_size<srcspan||output_size<outspan||(uintptr_t)src>UINTPTR_MAX-srcspan||(uintptr_t)dst>UINTPTR_MAX-outspan) return -1;
    if((uintptr_t)src < (uintptr_t)dst+outspan && (uintptr_t)dst < (uintptr_t)src+srcspan) return -1;
    for(k=0;k<4;k++) if(!isfinite(xs[k])||!isfinite(ys[k])||xs[k]<0||ys[k]<0||xs[k]>sw-1||ys[k]>sh-1) return -1;
    sign=0;
    for(k=0;k<4;k++) { double v=cross(xs[k],ys[k],xs[(k+1)%4],ys[(k+1)%4],xs[(k+2)%4],ys[(k+2)%4]); if(fabs(v)<1e-9) return -1; if(!sign) sign=v; else if(v*sign<=0) return -1; }
    if(fabs(dx3)>1e-12||fabs(dy3)>1e-12) {
        det=dx1*dy2-dx2*dy1; if(fabs(det)<1e-12) return -1;
        g=(dx3*dy2-dx2*dy3)/det; h=(dx1*dy3-dx3*dy1)/det;
    }
    z[0]=1;z[1]=1+g;z[2]=1+g+h;z[3]=1+h;
    for(k=0;k<4;k++) if(!isfinite(z[k])||z[k]<=1e-9) return -1;
    a=x1-x0+g*x1; b=x3-x0+h*x3; c=x0;
    d=y1-y0+g*y1; e=y3-y0+h*y3; f=y0;
    for(y=0;y<oh;y++) for(x=0;x<ow;x++) {
        double u=(double)x/(ow-1), v=(double)y/(oh-1), den=g*u+h*v+1;
        double sx=(a*u+b*v+c)/den, sy=(d*u+e*v+f)/den, fx,fy;
        int ix,iy,xx,yy,ch;
        if(sx<0) sx=0;
        if(sx>sw-1) sx=sw-1;
        if(sy<0) sy=0;
        if(sy>sh-1) sy=sh-1;
        ix=(int)sx; iy=(int)sy; xx=ix+1<sw?ix+1:ix; yy=iy+1<sh?iy+1:iy; fx=sx-ix; fy=sy-iy;
        for(ch=0;ch<3;ch++) {
            double p00=src[(size_t)iy*(size_t)stride+(size_t)ix*3+(size_t)ch];
            double p10=src[(size_t)iy*(size_t)stride+(size_t)xx*3+(size_t)ch];
            double p01=src[(size_t)yy*(size_t)stride+(size_t)ix*3+(size_t)ch];
            double p11=src[(size_t)yy*(size_t)stride+(size_t)xx*3+(size_t)ch];
            double result=(p00*(1-fx)+p10*fx)*(1-fy)+(p01*(1-fx)+p11*fx)*fy;
            dst[((size_t)y*(size_t)ow+(size_t)x)*3+(size_t)ch]=(unsigned char)(result+0.5);
        }
    }
    return 0;
}
