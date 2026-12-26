#include "src/runtime/xl6_value_equal.h"
#include "src/runtime/xl6_dict_graph_access.h"
#include "src/runtime/xl6_sequence_projection.h"

/* Read one actual slot under its owner's operation pin. Keep reference
 * identity and use the declared scalar projection for inline values. */
static bool equalSlot(const xvalue* left, const void* slot, unsigned transfer,
    const XL6_DictGraphViewV1* dict, XL6_Sequence* array,
    const xvalueconverter* converter, size_t index)
{
    if (!left || !slot) return false;
    if (transfer==3) return xl6ValueEqualV1(left,*(xvalue* const*)slot);
    xvalue* temporary=dict ? xl6DictGraphProjectSlotV1(dict,slot) :
        xl6SequenceProjectionTakeV1(array,
            xrtTypedArrayGetValue(xl6SequenceStorageV1(array),index,converter));
    if (!temporary) {
        if (!xrtGetError()) xrtSetErrorKind(XERR_MEMORY);
        return false;
    }
    bool equal=xl6ValueEqualV1(left,temporary);
    xerror* failure=xrtTakeError();
    xrtValueRelease(temporary);
    if (failure) { xrtClearError(); xrtSetErrorTake(failure); }
    return equal && !xrtGetError();
}

static bool equalArray(const xvalueviewv1* view, const xvalue* native)
{
    XL6_Sequence* owner=NULL;
    XL6_SequenceLayoutV1 layout;
    const xvalueconverter* converter=NULL;
    if (xl6SequenceBeginErasedReadRoleV1(native,XL6_SEQUENCE_ARRAY_V1,
            &owner,&layout,&converter)!=1) return false;
    xtypedarray* storage=xl6SequenceStorageV1(owner);
    bool equal=view->Count==xrtTypedArrayCount(storage);
    for (size_t i=0;equal && i<view->Count;++i) {
        const xvalue* item=xrtValueViewAtV1(view,i,NULL);
        const void* slot=xrtTypedArrayConstGet(storage,i);
        equal=equalSlot(item,slot,layout.transfer,NULL,owner,converter,i);
    }
    xl6SequenceEndV1(owner);
    return equal && !xrtGetError();
}

static bool equalObject(const xvalueviewv1* view, const xvalue* native)
{
    const xvaluehandleops* ops=NULL;
    ptr raw=NULL,user=NULL;
    XL6_DictGraphViewV1 dict={0};
    if (!xrtValueGetHandle(native,&raw,&ops,&user) ||
        xl6DictGraphBeginV1(ops,raw,user,xrtValueTypeId(native),&dict)!=1) return false;
    /* Compare by exact-length key, independent of insertion order. A
     * missing slot is distinct from a present slot holding a null value. */
    xvalueviewobjectiterv1 iter={0};
    bool equal=view->Count==xrtTypedDictCount(dict.storage) &&
        xrtValueViewObjectIterBeginV1(view,&iter);
    for (size_t i=0;equal && i<view->Count;++i) {
        xstrview key={0};
        const xvalue* item=NULL;
        equal=xrtValueViewObjectIterNextV1(&iter,&item,&key)==XVALUE_ITER_ITEM &&
            equalSlot(item,xrtTypedDictConstGet(dict.storage,key),
                dict.layout.value.transfer,&dict,NULL,NULL,0);
    }
    xl6DictGraphEndV1(&dict);
    return equal && !xrtGetError();
}

/* Only a wire container paired with a resident owner crosses representations.
 * Nominal wire objects (for example a TOML date) are not plain dictionaries. */
static bool mixedEqual(const xvalue* wire, const xvalue* native, xvaluetype tag)
{
    if (xrtValueTypeId(wire)) return false;
    XL6_CollectionIdentityFrameV1 frame={0};
    xvalueviewv1 view={0};
    bool equal=false;
    if (!xl6CollectionIdentityEnterV1(&frame)) return false;
    if (xrtValueViewBeginV1(wire,&view)) {
        equal=tag==XVALUE_ARRAY ? equalArray(&view,native) : equalObject(&view,native);
        if (!xrtValueViewEndV1(&view)) equal=false;
    }
    xl6CollectionIdentityLeaveV1(&frame);
    return equal && !xrtGetError();
}

bool xl6ValueEqualV1(const xvalue* left,const xvalue* right)
{
    if (!left || !right) return xl6SequenceReferenceEqualV1(left,right);
    xvaluetype a=xrtValueType(left),b=xrtValueType(right);
    if ((a==XVALUE_ARRAY || a==XVALUE_OBJECT) && b==XVALUE_HANDLE) return mixedEqual(left,right,a);
    if ((b==XVALUE_ARRAY || b==XVALUE_OBJECT) && a==XVALUE_HANDLE) return mixedEqual(right,left,b);
    return xrtValueEqual(left,right) || left==right;
}
