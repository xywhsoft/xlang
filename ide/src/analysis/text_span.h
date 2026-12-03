#ifndef XLS_TEXT_SPAN_H
#define XLS_TEXT_SPAN_H
#include <stddef.h>
#include <string.h>
/* Shared byte-diff core for already validated immutable UTF8. Keep scalar and
 * CRLF boundaries, including equal leading/trailing bytes inside a scalar.
 * The internal caller supplies valid data/output; this is not a validator.
 * A cancelled scan leaves output untouched. No allocation or text ownership. */
typedef struct xls_text_span {size_t start,beforeEnd,afterEnd;} xls_text_span;
static inline int xlsTextByteBoundary(const char* bytes,size_t size,size_t offset)
{
 return offset==size || (!((unsigned char)bytes[offset]>=0x80 && (unsigned char)bytes[offset]<0xc0) &&
     (!offset || bytes[offset-1]!='\r' || bytes[offset]!='\n'));
}
static inline int xlsTextSpanDiff(const char* left,size_t before,const char* right,size_t after,
 int (*cancelled)(void*),void* user,xls_text_span* output)
{
 const size_t blockSize=4096,pollInterval=65536;
 size_t limit=before<after ? before : after,prefix=0,suffix=0;
 /* Only the first unequal block needs byte-by-byte comparison. The block
  * size divides the cancellation interval so no poll boundary is skipped. */
 while(prefix<limit && left[prefix]==right[prefix]){
  if(cancelled && !(prefix%pollInterval) && cancelled(user))return -1;
  size_t block=limit-prefix;
  if(block>blockSize)block=blockSize;
  if(block>=64 && !memcmp(left+prefix,right+prefix,block)){prefix+=block;continue;}
  size_t end=prefix+block;
  do ++prefix; while(prefix<end && left[prefix]==right[prefix]);
  break;
 }
 if(prefix==before && prefix==after){*output=(xls_text_span){before,before,after};return 0;}
 while(prefix && (!xlsTextByteBoundary(left,before,prefix) || !xlsTextByteBoundary(right,after,prefix)))--prefix;
 limit-=prefix;
 while(suffix<limit && left[before-suffix-1]==right[after-suffix-1]){
  if(cancelled && !(suffix%pollInterval) && cancelled(user))return -1;
  size_t block=limit-suffix;
  if(block>blockSize)block=blockSize;
  if(block>=64 && !memcmp(left+before-suffix-block,right+after-suffix-block,block)){
   suffix+=block;
   continue;
  }
  size_t end=suffix+block;
  do ++suffix; while(suffix<end && left[before-suffix-1]==right[after-suffix-1]);
  break;
 }
 while(suffix && (!xlsTextByteBoundary(left,before,before-suffix) || !xlsTextByteBoundary(right,after,after-suffix)))--suffix;
 *output=(xls_text_span){prefix,before-suffix,after-suffix};return 1;
}
#endif
