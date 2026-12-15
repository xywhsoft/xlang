#ifndef XL6_C_OUTPUT_BYTES_H
#define XL6_C_OUTPUT_BYTES_H
/* When verified uses read only the pointer and length, keep the native
 * allocation in a private owning view until its ordinary cleanup edge. */
static inline bool xl6COutputBytesTakeUnboxedV1(void* data,uint64_t size,bool accepted,xbytesview* output)
{
    output->Data=NULL;output->Size=0;
    if(accepted && size<=INT64_MAX && size<=SIZE_MAX && (data || !size)){
        output->Data=(cbytes)data;output->Size=(size_t)size;
        return true;
    }
    if(accepted)xrtSetErrorKind(size>INT64_MAX || size>SIZE_MAX ? XERR_RANGE : XERR_STATE);
    xerror* error=xrtTakeError();
    xrtFree(data);
    xrtClearError();xrtSetErrorTake(error);
    return false;
}
/* Called exactly once after a native producer, even on status failure. Data
 * must be an independent allocation from the exact resident XRT allocator.
 * Admission transfers the payload without copying; the xvalue shell can fail.
 * NULL/0 is valid empty bytes. A non-NULL empty allocation is still released. */
static inline xvalue* xl6COutputBytesTakeV1(void* data,uint64_t size,bool accepted)
{
    bytes owned=(bytes)data;
    xvalue* result=NULL;
    if(accepted){
        if(size>INT64_MAX || size>SIZE_MAX)xrtSetErrorKind(XERR_RANGE);
        else if(!owned && size)xrtSetErrorKind(XERR_STATE);
        else if ((result=xrtValueBytesTake(&owned,(size_t)size))!=NULL) return result;
    }
    xerror* error=xrtTakeError();
    xrtFree(owned);
    xrtClearError();xrtSetErrorTake(error);
    return result;
}

/* RETURN already detached the view from its local owner. Consume it even
 * when the managed result shell cannot be allocated. */
static inline xvalue* xl6COutputBytesBoxV1(xbytesview view)
{
    return xl6COutputBytesTakeV1((void*)view.Data,view.Size,true);
}
#endif
