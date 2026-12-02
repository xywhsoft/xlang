/* 纯 XRT 数组与 C 对照，不导入任何扩展库。 */
#define XRT_MODULE_VALUE_CONTAINER
#include "xrt.h"
#include <stdbool.h>

xvalue* fixtureWireArray(int shape)
{
    xvalue* array = xrtValueArray();
    xvalue* value = NULL;
    if (array == NULL || shape == 0) return array;

    if (shape == 1 || shape == 2) {
        value = xrtValueString(XRT_STR_LITERAL("a\0b"));
        if (!value || !xrtValueArrayAppendTake(array, &value)) goto fail;
        value = xrtValueString(shape == 1 ? XRT_STR_LITERAL("汉字") : XRT_STR_LITERAL("其他"));
    } else {
        value = fixtureWireArray(1);
    }
    if (value && xrtValueArrayAppendTake(array, &value)) return array;

fail:
    xrtValueRelease(value);
    xrtValueRelease(array);
    return NULL;
}

bool fixtureWireControls(void)
{
    xvalue* a = fixtureWireArray(1);
    xvalue* b = fixtureWireArray(1);
    xvalue* distinct = fixtureWireArray(2);
    bool ok = a && b && distinct && xrtValueEqual(a, b) && xrtValueEqual(b, a) &&
        !xrtValueEqual(a, distinct) && !xrtValueEqual(distinct, a);
    xrtValueRelease(a);
    xrtValueRelease(b);
    xrtValueRelease(distinct);
    return ok;
}
