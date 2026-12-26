#include "src/runtime/xl6_array_erased.h"
#include "src/runtime/xl6_array_reference_value.h"
#include "src/runtime/xl6_array_index.h"
#include "src/runtime/xl6_sequence_projection.h"
#include "src/api/xl_foreign_error.h"
#include <limits.h>
#include <stdlib.h>

static XL6_Sequence* begin(const xvalue* value, XL6_SequenceLayoutV1* layout,
    const xvalueconverter** converter)
{
    XL6_Sequence* owner=NULL;
    int status=xl6SequenceBeginErasedArrayV1(value,&owner,layout,converter);
    if (!status) xrtSetErrorKind(XERR_TYPE);
    return status==1 ? owner : NULL;
}
static bool allocation(bool ok)
{ if (!ok && !xrtGetError()) xrtSetErrorKind(XERR_MEMORY); return ok; }
/* A wire array and a language Array have different physical tags. Compare
 * this pair only, holding both read scopes across every borrowed slot. XRT
 * retains its ordinary equality rules for all other pairs, including two
 * resident arrays (their declared element domains still matter). */
static bool mixedArrayEqual(const xvalue* wire, const xvalue* native)
{
    XL6_Sequence* owner=NULL;
    XL6_SequenceLayoutV1 layout;
    const xvalueconverter* converter=NULL;
    int status=xl6SequenceBeginErasedReadRoleV1(native,XL6_SEQUENCE_ARRAY_V1,
        &owner,&layout,&converter);
    if (status!=1) return false;

    XL6_CollectionIdentityFrameV1 frame={0};
    xvalueviewv1 view={0};
    bool equal=false;
    if (!xl6CollectionIdentityEnterV1(&frame)) goto done;
    if (!xrtValueViewBeginV1(wire,&view)) goto leave;
    xtypedarray* storage=xl6SequenceStorageV1(owner);
    if (view.Count!=xrtTypedArrayCount(storage)) goto close;
    for (size_t i=0;i<view.Count;++i) {
        const xvalue* a=xrtValueViewAtV1(&view,i,NULL);
        if (!a) goto close;
        /* Borrow managed slots. For inline elements use the owner's
         * canonical projection so XRT compares numbers without narrowing. */
        const xvalue* b;
        xvalue* temporary=NULL;
        if (layout.transfer==3) {
            const void* slot=xrtTypedArrayConstGet(storage,i);
            if (!slot) goto close;
            b=*(xvalue* const*)slot;
            if (!b) b=xrtValueNull();
        } else {
            temporary=xl6SequenceProjectionTakeV1(owner,xrtTypedArrayGetValue(storage,i,converter));
            if (!allocation(temporary!=NULL)) goto close;
            b=temporary;
        }
        bool same=xl6ValueEqualV1(a,b);
        if (temporary) {
            xerror* failure=xrtTakeError();
            xrtValueRelease(temporary);
            if (failure) { xrtClearError(); xrtSetErrorTake(failure); }
        }
        if (!same || xrtGetError()) goto close;
    }
    equal=true;
close:
    if (!xrtValueViewEndV1(&view)) equal=false;
leave:
    xl6CollectionIdentityLeaveV1(&frame);
done:
    xl6SequenceEndV1(owner);
    return equal && !xrtGetError();
}

bool xl6ValueEqualV1(const xvalue* left,const xvalue* right)
{
    if (!left || !right) return xl6SequenceReferenceEqualV1(left,right);
    xvaluetype a=xrtValueType(left),b=xrtValueType(right);
    if (a==XVALUE_ARRAY && b==XVALUE_HANDLE) return mixedArrayEqual(left,right);
    if (b==XVALUE_ARRAY && a==XVALUE_HANDLE) return mixedArrayEqual(right,left);
    return xrtValueEqual(left,right) || left==right;
}

static XL6_Sequence* beginRead(const xvalue* value,XL6_SequenceLayoutV1* layout,const xvalueconverter** converter)
{
    XL6_Sequence* owner=NULL;
    int status=xl6SequenceBeginErasedReadRoleV1(value,XL6_SEQUENCE_ARRAY_V1,&owner,layout,converter);
    if(!status)xrtSetErrorKind(XERR_TYPE);
    return status==1 ? owner:NULL;
}
xvalue* xl6ArrayEraseV1(const xvalue* source, uint64_t identity, uint64_t elementIdentity,
    unsigned int transfer, size_t size, const xrttype* type, const xvalueconverter* converter)
{
    if (transfer==3 && converter) { xrtSetErrorKind(XERR_ARGUMENT); return NULL; }
    XL6_Sequence* owner=xl6SequenceBeginRoleV1(source,XL6_SEQUENCE_ARRAY_V1,
        identity,elementIdentity,transfer,size,type);
    if (!owner) return NULL;
    const xvalueconverter* policy=transfer==3 ? xl6ArrayReferenceConverterV1() : converter;
    xvalue* result=NULL;
    if (xl6SequenceBindProjectionV1(owner,policy)) result=xrtValueRetain(source);
    xl6SequenceEndV1(owner); return result;
}
xvalue* xl6ArrayProjectionTakeV1(xvalue* source, uint64_t identity, uint64_t elementIdentity,
    unsigned int transfer, size_t size, const xrttype* type, const xvalueconverter* converter)
{
    if (!source) { if (!xrtGetError()) xrtSetErrorKind(XERR_ARGUMENT); return NULL; }
    xvalue* projected=xl6ArrayEraseV1(source,identity,elementIdentity,transfer,size,type,converter);
    if (projected) { xrtValueRelease(source); return projected; }
    xerror* failure=xrtTakeError();
    xl6_error_scope cleanup={0};
    if (!xl6ErrorScopeBegin(&cleanup)) abort();
    xrtSetErrorTake(failure); xl6ErrorScopeCaptureFailure(&cleanup);
    xrtValueRelease(source);
    xl6_error_result outcome=xl6ErrorScopeEnd(&cleanup);
    if (!outcome.ok) xrtSetErrorTake(outcome.error);
    return NULL;
}
static xvalue* read(const xvalue* source, int64_t index, bool take)
{
    XL6_SequenceLayoutV1 layout; const xvalueconverter* converter;
    XL6_Sequence* owner=take ? begin(source,&layout,&converter):beginRead(source,&layout,&converter);
    if (!owner) return NULL;
    xtypedarray* storage=xl6SequenceStorageV1(owner); size_t at;
    xvalue* result=NULL;
    if (xl6ArrayIndexV1(index,xrtTypedArrayCount(storage),false,&at)) {
        result=xl6SequenceProjectionTakeV1(owner,xrtTypedArrayGetValue(storage,at,converter));
        (void)allocation(result!=NULL);
        if (result && take && !xrtTypedArrayRemove(storage,at,1)) {
            xerror* error=xrtTakeError(); xrtValueRelease(result); result=NULL;
            xrtClearError(); xrtSetErrorTake(error);
        }
    }
    xl6SequenceEndV1(owner); return result;
}
xvalue* xl6ArrayErasedReadV1(const xvalue* source, int64_t index) { return read(source,index,false); }
xvalue* xl6ArrayErasedTakeV1(const xvalue* source, int64_t index) { return read(source,index,true); }
typedef enum Write { SET, PUSH, INSERT } Write;
static bool writePinned(XL6_Sequence* owner, const xvalueconverter* converter,
    int64_t index, const xvalue* item, Write operation)
{
    xtypedarray* storage=xl6SequenceStorageV1(owner); size_t at;
    bool ok=false;
    if (operation==PUSH) ok=xl6SequenceAdmitValueV1(owner,item) && allocation(xrtTypedArrayPushValue(storage,item,converter));
    else if (xl6ArrayIndexV1(index,xrtTypedArrayCount(storage),operation==INSERT,&at))
        ok=xl6SequenceAdmitValueV1(owner,item) && allocation(operation==SET ? xrtTypedArraySetValue(storage,at,item,converter) :
                                     xrtTypedArrayInsertValue(storage,at,item,converter));
    return ok;
}
static bool write(const xvalue* source, int64_t index, const xvalue* item, Write operation)
{
    if (!item) { xrtSetErrorKind(XERR_ARGUMENT); return false; }
    XL6_SequenceLayoutV1 layout; const xvalueconverter* converter;
    XL6_Sequence* owner=begin(source,&layout,&converter);
    if (!owner) return false;
    bool ok=writePinned(owner,converter,index,item,operation);
    xl6SequenceEndV1(owner); return ok;
}
bool xl6ArrayErasedSetV1(const xvalue* source, int64_t index, const xvalue* item) { return write(source,index,item,SET); }
bool xl6ArrayErasedPushV1(const xvalue* source, const xvalue* item) { return write(source,0,item,PUSH); }
bool xl6ArrayErasedInsertV1(const xvalue* source, int64_t index, const xvalue* item) { return write(source,index,item,INSERT); }
static void consume(xvalue* item)
{
    if (!item) return;
    /* A language destructor reports to the immediate callback boundary as
     * well as to XRT's diagnostic slot. Join the primary outcome before
     * dropping, so neither channel can replace an insertion failure. */
    xl6_error_scope cleanup={0};
    xerror* primary=xrtTakeError();
    /* This operation owns its own diagnostic, not an outer cleanup's earlier
     * error. A nested native call still reports its local failure to its
     * caller; propagation keeps an already-failed parent latched separately. */
    if (!xl6ErrorScopeBegin(&cleanup)) abort();
    if (primary) {
        xrtSetErrorTake(primary);
        xl6ErrorScopeCaptureFailure(&cleanup);
    }
    xrtValueRelease(item);
    xl6_error_result outcome=xl6ErrorScopeEnd(&cleanup);
    if (!outcome.ok) xl6ErrorScopePropagateFailure(outcome);
}
static bool writeTake(xvalue* source, int64_t index, xvalue* item, Write operation)
{
    if (!source || !item) {
        xrtSetErrorKind(XERR_ARGUMENT); consume(item); return false;
    }
    XL6_Sequence* owner=NULL; XL6_SequenceLayoutV1 layout;
    const xvalueconverter* converter=NULL;
    int status=xl6SequenceBeginErasedArrayV1(source,&owner,&layout,&converter);
    bool ok=false;
    if (status>0) {
        ok=writePinned(owner,converter,index,item,operation);
        /* Drop the consumed shell while the native operation pin still owns
         * the receiver. Cleanup cannot retire storage or reenter its mutation. */
        consume(item); xl6SequenceEndV1(owner); return ok;
    }
    if (!status) {
        if (xrtValueType(source)!=XVALUE_ARRAY) xrtSetErrorKind(XERR_TYPE);
        /* Take leaves the item with us on failure. The New shortcut drops
         * it before this boundary can protect the operation's first error. */
        else if (operation==PUSH) ok=xrtValueArrayAppendTake(source,&item);
        else {
            size_t at;
            if (xl6ArrayIndexV1(index,xrtValueCount(source),false,&at))
                ok=xrtValueArraySetTake(source,at,&item);
        }
    }
    consume(item); return ok;
}
bool xl6ArrayValueAppendTakeV1(xvalue* source, xvalue* item)
{ return writeTake(source,0,item,PUSH); }
bool xl6ArrayValueSetTakeV1(xvalue* source, int64_t index, xvalue* item)
{ return writeTake(source,index,item,SET); }
int64_t xl6ArrayErasedSizeV1(const xvalue* source)
{
    XL6_SequenceLayoutV1 layout; const xvalueconverter* converter;
    XL6_Sequence* owner=beginRead(source,&layout,&converter);
    if (!owner) return 0;
    size_t count=xrtTypedArrayCount(xl6SequenceStorageV1(owner));
    xl6SequenceEndV1(owner);
    if (count>INT64_MAX) { xrtSetErrorKind(XERR_RANGE); return 0; }
    return (int64_t)count;
}
/* Consumes the source operation pin, including on allocation failure. */
static xvalue* clonePinned(XL6_Sequence* owner, const XL6_SequenceLayoutV1* layout,
    const xvalueconverter* converter)
{
    xtypedarray* storage=xrtTypedArrayClone(xl6SequenceStorageV1(owner));
    XL6_SequenceAdmissionV3 admission={0};
    if (storage && !xl6SequenceAdmissionCopyV3(owner,&admission)) {
        xerror* error=xrtTakeError(); xrtTypedArrayDestroy(storage); storage=NULL;
        xrtClearError(); xrtSetErrorTake(error);
    }
    xl6SequenceEndV1(owner);
    xvalue* result=xl6SequenceWrapV1(storage,layout->identity,layout->elementIdentity,
        layout->transfer,layout->size,layout->type);
    if (!result) { xl6SequenceAdmissionDropV3(&admission); return NULL; }
    owner=xl6SequenceBeginRoleV1(result,XL6_SEQUENCE_ARRAY_V1,layout->identity,
        layout->elementIdentity,layout->transfer,layout->size,layout->type);
    if (!owner || !xl6SequenceAdmissionTakeV3(owner,&admission) || !xl6SequenceBindProjectionV1(owner,converter)) {
        if (owner) xl6SequenceEndV1(owner);
        xerror* saved=xrtTakeError(); xrtValueRelease(result); xrtClearError(); xrtSetErrorTake(saved);
        xl6SequenceAdmissionDropV3(&admission);
        return NULL;
    }
    xl6SequenceEndV1(owner); return result;
}
xvalue* xl6ArrayErasedCloneV1(const xvalue* source)
{
    XL6_SequenceLayoutV1 layout; const xvalueconverter* converter;
    XL6_Sequence* owner=beginRead(source,&layout,&converter);
    return owner ? clonePinned(owner,&layout,converter) : NULL;
}
xvalue* xl6ValueCloneV1(const xvalue* source)
{
    xerror* incoming=xrtGetError() ? xrtTakeError() : NULL;
    xl6_error_scope operation={0};
    if (!xl6ErrorScopeBegin(&operation)) {
        xrtErrorFree(incoming);
        return NULL;
    }
    XL6_Sequence* owner=NULL; XL6_SequenceLayoutV1 layout;
    const xvalueconverter* converter=NULL;
    int status=xl6SequenceBeginErasedReadRoleV1(source,XL6_SEQUENCE_ARRAY_V1,&owner,&layout,&converter);
    xvalue* result=status<0 ? NULL : status ? clonePinned(owner,&layout,converter) : xrtValueClone(source);
    if (!result || xrtGetError()) xl6ErrorScopeCaptureFailure(&operation);
    if (operation.failed) { consume(result); result=NULL; }
    xl6_error_result outcome=xl6ErrorScopeEnd(&operation);
    if (!outcome.ok) { xrtErrorFree(incoming); xrtSetErrorTake(outcome.error); }
    else if (incoming) xrtSetErrorTake(incoming);
    return result;
}
bool xl6ArrayErasedClearV1(const xvalue* source)
{
    XL6_SequenceLayoutV1 layout; const xvalueconverter* converter;
    XL6_Sequence* owner=begin(source,&layout,&converter);
    if (!owner) return false;
    xrtTypedArrayClear(xl6SequenceStorageV1(owner));
    xl6SequenceEndV1(owner);
    return !xrtGetError();
}
