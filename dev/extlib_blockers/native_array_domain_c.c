/* Single-element XRT producers exercise primitive and reference layouts. */
#define XRT_MODULE_VALUE_CONTAINER
#include "xrt.h"

xvalue* fixtureWireScalar(int shape)
{
    xvalue* array = xrtValueArray();
    if (!array || !shape) return array;
    xvalue* item;
    switch (shape) {
    case 1: item = xrtValueUInt(34); break;
    case 2: item = xrtValueInt(9007199254740993LL); break;
    case 3: item = xrtValueFloat(34.0); break;
    case 4: item = xrtValueBool(true); break;
    case 5: item = xrtValueNull(); break;
    case 6: item = xrtValueString(XRT_STR_LITERAL("a\0b")); break;
    default: item = fixtureWireScalar(1); break;
    }
    if (item && xrtValueArrayAppendTake(array, &item)) return array;
    xrtValueRelease(item);
    xrtValueRelease(array);
    return NULL;
}
