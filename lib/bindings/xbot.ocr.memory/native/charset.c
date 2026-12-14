#include "xbot_ocr_charset.h"
#include "xrt.h"
#include <stdint.h>
#include <string.h>
#define CHARSET_BYTES_LIMIT (4u*1024u*1024u)
struct XbotOcrCharset { char *data; size_t *offsets,*lengths;size_t lines,classes; };
void xbot_ocr_charset_close(XbotOcrCharset *c){if(c){xrtFree(c->offsets);xrtFree(c->lengths);xrtFree(c->data);xrtFree(c);}}
XbotOcrCharset *xbot_ocr_charset_create(const void *utf8,size_t size,size_t classes){
 const char *src=(const char*)utf8;size_t lines=0,i,start;XbotOcrCharset *c=NULL;
 if(!src||!size||size>CHARSET_BYTES_LIMIT||classes<2||classes>65538||memchr(src,0,size)||!xrtUtf8Valid((xstrview){src,size},NULL))return NULL;
 for(i=0;i<size;i++)if(src[i]=='\n')lines++;
 if(src[size-1]!='\n')lines++;
 if(!lines||lines>65536||!(classes==lines+1||classes==lines+2))return NULL;
 c=(XbotOcrCharset*)xrtCalloc(1,sizeof(*c));if(!c)return NULL;
 c->data=(char*)xrtMalloc(size);c->offsets=(size_t*)xrtMalloc(lines*sizeof(size_t));c->lengths=(size_t*)xrtMalloc(lines*sizeof(size_t));
 if(!c->data||!c->offsets||!c->lengths){xbot_ocr_charset_close(c);return NULL;}
 memcpy(c->data,src,size);c->lines=lines;c->classes=classes;
 start=0;i=0;
 while(start<size){size_t end=start,stop;while(end<size&&src[end]!='\n')end++;stop=end;if(stop>start&&src[stop-1]=='\r')stop--;
  if(stop==start||memchr(src+start,'\r',stop-start)){xbot_ocr_charset_close(c);return NULL;}
  c->offsets[i]=start;c->lengths[i]=stop-start;i++;start=end+1;}
 return c;
}
static int overlap(const void *a,size_t an,const void *b,size_t bn){uintptr_t x=(uintptr_t)a,y=(uintptr_t)b;if(!an||!bn)return 0;if(x>UINTPTR_MAX-an||y>UINTPTR_MAX-bn)return 1;return x<y+bn&&y<x+an;}
int xbot_ocr_charset_text(const XbotOcrCharset *c,const uint32_t *indices,size_t count,char *output,size_t capacity,size_t *required){
 size_t i,needed=1,pos=0;if(!c||!required||(count&&!indices)||(!output&&capacity)||count>SIZE_MAX/sizeof(*indices))return -1;
 if(overlap(required,sizeof(*required),indices,count*sizeof(*indices))||overlap(required,sizeof(*required),output,capacity)||overlap(indices,count*sizeof(*indices),output,capacity))return -1;
 for(i=0;i<count;i++){uint32_t v=indices[i];size_t n;if(!v||v>=c->classes)return -1;n=v<=c->lines?c->lengths[v-1]:1;if(n>CHARSET_BYTES_LIMIT-needed)return -1;needed+=n;}
 *required=needed;if(capacity<needed)return -2;
 for(i=0;i<count;i++){uint32_t v=indices[i];if(v<=c->lines){size_t n=c->lengths[v-1];memcpy(output+pos,c->data+c->offsets[v-1],n);pos+=n;}else output[pos++]=' ';}
 output[pos]=0;return 0;
}
