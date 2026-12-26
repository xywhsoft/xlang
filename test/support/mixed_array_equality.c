/* Link against the same runtime objects as a public-source driver. */
#include "src/runtime/xl6_array.h"
#include "src/runtime/xl6_array_erased.h"
#include "src/runtime/xl6_value_equal.h"
#include "src/runtime/xl6_dict.h"
#include "src/runtime/xl6_array_admission.h"
#include <assert.h>
#include <stdio.h>

#define LAYOUT 1001,2001,1,sizeof(int32_t),xrtTypeInt32()

static void checkObject(void)
{
    XL6_DictLayoutV1 t={3001,{3002,3003,2,sizeof(xstrview),xl6StringTypeV1()}};
    xvalue* witness=xl6SequencePrimitiveCreateV1(1,t.value.identity,t.value.elementIdentity,
        2,t.value.size,t.value.type,XL6_VALUE_ADMIT_STRING,false,t.value.elementIdentity);
    assert(witness);
    xvalue* dict=xl6DictProjectionTakeV1(xl6DictCreateTakeV1(&t,witness),&t,xl6StringConverterV1());
    xstrview key=XRT_STR_LITERAL("a\0b"), text=XRT_STR_LITERAL("fixture");
    xvalue* wire=xrtValueObject();
    xvalue* item=xrtValueString(text);
    assert(dict && wire && item && xl6DictSetV1(dict,&t,key,&text));
    assert(xrtValueObjectSetTake(wire,key,&item));
    assert(xl6ValueEqualV1(wire,dict) && xl6ValueEqualV1(dict,wire));
    assert(xrtMemDebugFailAfter(0));
    bool equal=xl6ValueEqualV1(dict,wire);
    assert(xrtMemDebugFailAfter(-1));
    assert(!equal);
    xrtClearError();
    assert(xl6DictSetV1(dict,&t,key,&text) && xl6ValueEqualV1(dict,wire));
    /* A nominal object does not become a plain dictionary through a match
     * on the visible fields alone. */
    assert(xrtValueTypeIdBind(wire,4001));
    assert(!xl6ValueEqualV1(wire,dict) && !xl6ValueEqualV1(dict,wire) && !xrtGetError());
    xrtValueRelease(dict);
    xrtValueRelease(wire);
}

int main(void)
{
    xvalue* array=xl6ArrayCreateV1(LAYOUT);
    int32_t number=98765;
    assert(array && xl6ArrayPushV1(array,LAYOUT,&number));
    xvalue* alias=xl6ArrayEraseV1(array,LAYOUT,NULL);
    xvalue* wire=xrtValueArray();
    xvalue* first=xrtValueInt(number);
    assert(alias==array && wire && first && xrtValueArrayAppendTake(wire,&first));
    assert(xl6ValueEqualV1(array,wire) && xl6ValueEqualV1(wire,array));

    /* A busy wire must fail without leaving a read scope or an Array pin. */
    xvalueviewv1 busy={0};
    assert(xrtValueViewBeginV1(wire,&busy));
    assert(!xl6ValueEqualV1(array,wire) && xrtGetError());
    xrtClearError();
    assert(xrtValueViewEndV1(&busy));
    assert(xl6ArraySetV1(array,LAYOUT,0,&number));

    XL6_Sequence* owner=xl6SequenceBeginRoleV1(array,XL6_SEQUENCE_ARRAY_V1,LAYOUT);
    assert(owner && !xl6ValueEqualV1(wire,array) && xrtGetError());
    xrtClearError();
    xl6SequenceEndV1(owner);
    assert(xl6ValueEqualV1(array,wire));

    /* Exercise the shared recursion guard without constructing a cyclic owner. */
    XL6_CollectionIdentityFrameV1 frames[XL6_SEQUENCE_IDENTITY_DEPTH_MAX_V1]={0};
    for (size_t i=0;i<XL6_SEQUENCE_IDENTITY_DEPTH_MAX_V1;++i)
        assert(xl6CollectionIdentityEnterV1(&frames[i]));
    assert(!xl6ValueEqualV1(wire,array) && xrtGetError());
    xrtClearError();
    for (size_t i=XL6_SEQUENCE_IDENTITY_DEPTH_MAX_V1;i;--i)
        xl6CollectionIdentityLeaveV1(&frames[i-1]);
    assert(xl6ValueEqualV1(array,wire));

    /* OOM when boxing a primitive must leave both inputs reusable. */
    assert(xrtMemDebugFailAfter(0));
    bool equal=xl6ValueEqualV1(array,wire);
    assert(xrtMemDebugFailAfter(-1));
    assert(!equal);
    xrtClearError();
    assert(xl6ValueEqualV1(wire,array) && !xrtGetError());
    assert(xl6ArraySetV1(array,LAYOUT,0,&number));
    assert(xrtValueViewBeginV1(wire,&busy) && xrtValueViewEndV1(&busy));
    xrtValueRelease(wire);
    xrtValueRelease(alias);
    xrtValueRelease(array);
    assert(!xrtGetError());
    checkObject();
    assert(!xrtGetError());
    puts("mixed container pins, depth, nominal types and allocation failure PASS");
    return 0;
}
