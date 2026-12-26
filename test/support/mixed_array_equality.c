/* Link against the same runtime objects as a public-source driver. */
#include "src/runtime/xl6_array.h"
#include "src/runtime/xl6_array_erased.h"
#include <assert.h>
#include <stdio.h>

#define LAYOUT 1001,2001,1,sizeof(int32_t),xrtTypeInt32()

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

    /* A busy wire must fail without leaking the already acquired Array pin. */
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
    puts("mixed array pins, depth and allocation failure PASS");
    return 0;
}
