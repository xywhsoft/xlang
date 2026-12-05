#include "xl6_text_value.h"

xvalue* xl6NetLocalHardwareV1(void)
{
    size_t capacity=64;
    for(unsigned attempt=0;attempt<8;++attempt){
        bytes data=xrtMalloc(capacity);if(!data)return NULL;
        size_t size=xrtNetLocalHardware(data,capacity);
        if(size==XRT_NPOS){xrtFree(data);return NULL;}
        if(size>capacity){xrtFree(data);xrtClearError();capacity=size;continue;}
        xvalue* result=xrtValueBytesTake(&data,size);xrtFree(data);return result;
    }
    xrtSetErrorKind(XERR_STATE);return NULL;
}
