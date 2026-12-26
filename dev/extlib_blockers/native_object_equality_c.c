/* Native object control for key lengths, null slots and mixed nesting. */
#define XRT_MODULE_VALUE_CONTAINER
#include "xrt.h"

static bool put(xvalue* object, xstrview key, xvalue* item)
{
    if (item && xrtValueObjectSetTake(object,key,&item)) return true;
    xrtValueRelease(item);
    return false;
}

xvalue* fixtureWireObject(int kind)
{
    xvalue* result=xrtValueObject();
    if (!result || !kind) return result;
    if (kind==1) {
        if (put(result,XRT_STR_LITERAL("a\0b"),xrtValueString(XRT_STR_LITERAL("汉字"))) &&
            put(result,XRT_STR_LITERAL("missing"),xrtValueNull())) return result;
    } else if (kind==2) {
        xvalue* items=xrtValueArray();
        xvalue* nested=fixtureWireObject(1);
        if (items && nested && xrtValueArrayAppendTake(items,&nested)) {
            if (put(result,XRT_STR_LITERAL("items"),items)) return result;
        } else {
            xrtValueRelease(nested);
            xrtValueRelease(items);
        }
    } else if (put(result,XRT_STR_LITERAL("a"),xrtValueInt(1)) &&
               put(result,XRT_STR_LITERAL("b"),xrtValueUInt(2))) return result;
    xrtValueRelease(result);
    return NULL;
}
