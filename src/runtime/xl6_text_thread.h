#ifndef XL6_TEXT_THREAD_H
#define XL6_TEXT_THREAD_H
#include "xl6_text_internal.h"
#include "xl6_text_thread_raw.h"

#if !defined(XRT_SINGLE_HEADER) || defined(XRT_FEATURE_THREAD)
static inline bool xl6TextThreadInit(XL6_TextThreadOwner* owner)
{
    xthread* current=xrtThreadCurrent();
    if (current) {owner->managed=xrtThreadRef(current);return owner->managed!=NULL;}
    owner->external=xrtThreadCurrentId();return true;
}
static inline void xl6TextThreadDrop(XL6_TextThreadOwner* owner)
{xrtThreadDestroy(owner->managed);owner->managed=NULL;}
#endif
#endif
