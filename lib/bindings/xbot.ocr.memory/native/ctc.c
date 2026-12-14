#include "xbot_ocr_ctc.h"
#include <math.h>
#include <string.h>
#include <stdint.h>

static int overlap(const void *a,size_t an,const void *b,size_t bn) {
 uintptr_t x=(uintptr_t)a,y=(uintptr_t)b;
 if(!an||!bn)return 0;
 if(x>UINTPTR_MAX-an||y>UINTPTR_MAX-bn)return 1;
 return x<y+bn&&y<x+an;
}
int xbot_ocr_ctc_decode(const void *data,size_t bytes,size_t batch,size_t time,
 size_t classes,size_t batch_index,size_t blank,uint32_t *indices,float *probabilities,
 size_t capacity,size_t *count,double *score) {
 const unsigned char *src=(const unsigned char*)data;size_t total,t,k,previous=SIZE_MAX,needed=0;double sum=0;
 if(!count||!score)return -1;
 /* Scalars must not alias input or either output; resetting them on failure
  * would otherwise corrupt the input, or publish partial results. */
 if(!src||!batch||!time||!classes||classes>UINT32_MAX||blank>=classes||batch_index>=batch||
    batch>SIZE_MAX/time||batch*time>SIZE_MAX/classes)return -1;
 total=batch*time*classes;
 if(total>67108864u||total>SIZE_MAX/sizeof(float)||bytes!=total*sizeof(float)||capacity>SIZE_MAX/sizeof(float))return -1;
 if((capacity&&(!indices||!probabilities))||overlap(src,bytes,indices,capacity*sizeof(*indices))||
    overlap(src,bytes,probabilities,capacity*sizeof(*probabilities))||
    overlap(indices,capacity*sizeof(*indices),probabilities,capacity*sizeof(*probabilities))||
    overlap(count,sizeof(*count),src,bytes)||overlap(score,sizeof(*score),src,bytes)||
    overlap(count,sizeof(*count),score,sizeof(*score))||overlap(count,sizeof(*count),indices,capacity*sizeof(*indices))||
    overlap(count,sizeof(*count),probabilities,capacity*sizeof(*probabilities))||overlap(score,sizeof(*score),indices,capacity*sizeof(*indices))||
    overlap(score,sizeof(*score),probabilities,capacity*sizeof(*probabilities)))return -1;
 for(t=0;t<time;t++) {
  float best=-1.0f;size_t best_index=0;
  for(k=0;k<classes;k++){float value;memcpy(&value,src+((batch_index*time+t)*classes+k)*sizeof(float),sizeof value);
   if(!isfinite(value)||value<0.0f||value>1.0f)return -1;
   if(value>best){best=value;best_index=k;}}
  if(best_index!=blank&&best_index!=previous){needed++;sum+=(double)best;}
  previous=best_index;
 }
 *count=needed;*score=needed?sum/(double)needed:0.0;
 if(needed>capacity)return -2;
 previous=SIZE_MAX;needed=0;
 for(t=0;t<time;t++) {
  float best=-1.0f;size_t best_index=0;
  for(k=0;k<classes;k++){float value;memcpy(&value,src+((batch_index*time+t)*classes+k)*sizeof(float),sizeof value);if(value>best){best=value;best_index=k;}}
  if(best_index!=blank&&best_index!=previous){indices[needed]=(uint32_t)best_index;probabilities[needed]=best;needed++;}
  previous=best_index;
 }
 return 0;
}
