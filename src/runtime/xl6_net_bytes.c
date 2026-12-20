#include "xl6_net_bytes_internal.h"
static void* copy(xbytesview view,int64_t size)
{
    if(!xl6BufferSelect(&view,size)){xl6NetBytesFailedV1();return NULL;}
    xnetbytes* result=xrtNetBytesCopy(view.Data,view.Size);
    if(!result)xl6NetBytesFailedV1();
    return result;
}
void* xl6NetBytesCreateV1(void){return copy((xbytesview){0},-1);}
void* xl6NetBytesAdoptV1(void* owned)
{
    if(!owned){xrtSetErrorKind(XERR_ARGUMENT);xl6NetBytesFailedV1();return NULL;}
    if(xrtNetBytesView(owned).Size>(size_t)INT64_MAX){
        xrtNetBytesDestroy(owned);xrtSetErrorKind(XERR_RANGE);xl6NetBytesFailedV1();return NULL;
    }
    return owned;
}
void* xl6NetBytesFromTextV1(xstrview text,int64_t size)
{return copy((xbytesview){(const uint8_t*)text.Data,text.Size},size);}
void* xl6NetBytesFromBytesV1(const xvalue* value,int64_t size)
{
    xbytesview view={0};
    if(!xl6BufferBytesInput(value,size,&view)){xl6NetBytesFailedV1();return NULL;}
    return copy(view,-1);
}
/* Only immutable, nonempty bytes can escape into the transport. The
 * consumer may release on another thread after the calling module retires.
 * Both this function and the reference it drops belong to the runtime. */
static void releaseNetRef(ptr owner,cbytes data,size_t size)
{
    (void)data;
    (void)size;
    xrtValueRelease(owner);
}
bool xl6NetRefFromBytesV1(const xvalue* value,xnetref* output)
{
    if(!output){xrtSetErrorKind(XERR_ARGUMENT);return false;}
    *output=(xnetref){0};
    xbytesview view={0};
    if(!xrtValueGetBytes(value,&view))return false;
    if(!view.Size){xrtSetErrorKind(XERR_ARGUMENT);return false;}
    xvalue* owner=xrtValueRetain(value);
    if(!owner)return false;
    *output=(xnetref){view.Data,view.Size,releaseNetRef,owner};
    return true;
}
void xl6NetBytesDestroyV1(void* raw){xrtNetBytesDestroy(raw);}
int64_t xl6NetBytesLengthV1(const void* raw){return (int64_t)xrtNetBytesView(raw).Size;}
int64_t xl6NetBytesByteAtV1(const void* raw,int64_t index)
{
    xbytesview view={0};
    if(!xl6NetBytesRangeV1(raw,1,index,&view)||!view.Size){
        if(!xrtGetError())xrtSetErrorKind(XERR_RANGE);
        xl6NetBytesFailedV1();return 0;
    }
    return view.Data[0];
}
xvalue* xl6NetBytesToBytesV1(const void* raw,int64_t size,int64_t offset)
{
    xbytesview view={0};
    if(!xl6NetBytesRangeV1(raw,size,offset,&view)){xl6NetBytesFailedV1();return NULL;}
    xvalue* result=xrtValueBytes(view);if(!result)xl6NetBytesFailedV1();return result;
}
static bool trace(const xvalue* value,xrtownershipvisitor visit,void* context)
{
    void* raw=NULL;void* user=NULL;const xvaluehandleops* ops=NULL;
    return visit&&xrtValueGetHandle(value,&raw,&ops,&user)&&raw&&!user&&
        ops==xl6NetBytesHandlePolicyV1Get()->Ops&&visit(xrtNetBytesOwnership(raw),context);
}
XL6_DEFINE_NATIVE_HANDLE_POLICY(xl6NetBytesHandlePolicyV1Get,xl6NetBytesDestroyV1,trace)
