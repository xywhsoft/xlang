#define XRT_MODULE_VALUE_CONTAINER
#define XRT_MODULE_MEMORY_DEBUG
#include "xrt.h"
#include <xl_value_read.h>
#include <string.h>
extern void read_view_mutate(void);
static void foreignDrop(ptr raw, ptr context) { (void)raw; (void)context; }
int64 read_view_probe(xvalue* words, xvalue* options)
{
    XL_ValueReadV1 array = {0}, dict = {0};
    int64 result = 0;
    if (!xrtMemDebugFailAfter(0)) return 0;
    if (!xlValueReadBeginV1(xlValueBorrowV1(words), &array)) goto done;
    if (!xlValueReadBeginV1(xlValueBorrowV1(options), &dict)) goto done;
    if (array.kind != XVALUE_ARRAY || array.count != 2 || dict.kind != XVALUE_OBJECT) goto done;
    XL_ValueBorrowV1 first = xlValueReadAtV1(&array, 0, NULL);
    if (first.kind != XVALUE_STRING || first.ref || first.data.text.Size != 3 ||
        memcmp(first.data.text.Data, "a\0b", 3)) goto done;
    for (int i = 0; i < 2000; ++i) {
        XL_ValueBorrowV1 again = xlValueReadAtV1(&array, 0, NULL);
        if (again.data.text.Data != first.data.text.Data || again.data.text.Size != 3) goto done;
    }
    XL_ValueBorrowV1 name = xlValueReadFindV1(&dict, (xstrview){"name", 4});
    if (name.kind != XVALUE_STRING || name.ref || name.data.text.Size != 6 ||
        memcmp(name.data.text.Data, "native", 6)) goto done;
    XL_ValueReadObjectIterV1 cursor = {0};
    XL_ValueBorrowV1 item;
    if (!xlValueReadObjectIterBeginV1(&dict, &cursor) ||
        xlValueReadObjectIterNextV1(&cursor, &item, NULL) != XVALUE_ITER_ITEM ||
        item.ref || item.kind != XVALUE_STRING || item.data.text.Data != name.data.text.Data ||
        item.data.text.Size != name.data.text.Size ||
        xlValueReadObjectIterNextV1(&cursor, &item, NULL) != XVALUE_ITER_ITEM ||
        item.ref || item.kind != XVALUE_STRING || !item.data.text.Data || item.data.text.Size) goto done;
    if (xrtMemDebugFailTriggered()) goto done;
    xrtMemDebugFailClear();
    XL_ValueBorrowV1 absent = xlValueReadFindV1(&dict, (xstrview){"absent", 6});
    if (absent.ref || absent.kind != XVALUE_NULL || xrtGetError()) goto done;
    /* Reentrant mutation failure is checked by a separate call below. */
    if (xrtGetError()) goto done;
    XL_ValueReadV1 copy = array;
    if (xlValueReadEndV1(&copy)) goto done;
    xrtClearError();
    (void)xlValueReadAtV1(&array, 2, NULL);
    if (!xrtGetError()) goto done;
    xrtClearError();
    static const xvaluehandleops foreign = {NULL, foreignDrop, NULL, NULL};
    ptr raw = (ptr)1;
    xvalue* unknown = xrtValueHandleTake(&raw, &foreign, NULL);
    if (!unknown) goto done;
    XL_ValueReadV1 rejected = {0};
    bool accepted = xlValueReadBeginV1(xlValueBorrowV1(unknown), &rejected);
    if (accepted) (void)xlValueReadEndV1(&rejected);
    bool diagnosed = xrtGetError() != NULL;
    xrtClearError(); xrtValueRelease(unknown);
    if (accepted || !diagnosed) goto done;
    result = 1;
done:
    xrtMemDebugFailClear();
    if (!xlValueReadEndV1(&dict)) result = 0;
    if (!xlValueReadEndV1(&array)) result = 0;
    if (!xlValueReadEndV1(&array)) result = 0;
    return result;
}

int64 read_view_reenter(xvalue* words)
{
    XL_ValueReadV1 view = {0};
    if (!xlValueReadBeginV1(xlValueBorrowV1(words), &view)) return 0;
    read_view_mutate();
    /* Preserve the callback's error while releasing every native borrow.
     * The outer language catch observes the authoritative foreign-call failure. */
    xerror* failure = xrtTakeError();
    bool ended = xlValueReadEndV1(&view);
    if (failure) { xrtClearError(); xrtSetErrorTake(failure); }
    return ended ? 1 : 0;
}

/* COM's missing/IDispatch arguments can use array<point>, without boxing slots. */
static int addressToken;
ptr read_view_address(void) { return &addressToken; }
int64 read_view_pointer_probe(xvalue* values, ptr expected)
{
    XL_ValueReadV1 view = {0};
    int64 result = 0;
    if (!xlValueReadBeginV1(xlValueBorrowV1(values), &view)) return 0;
    XL_ValueBorrowV1 first = xlValueReadAtV1(&view, 0, NULL);
    XL_ValueBorrowV1 second = xlValueReadAtV1(&view, 1, NULL);
    if (view.count != 2 || first.kind != XVALUE_POINTER || first.ref ||
        (ptr)(uintptr_t)first.data.unsignedInteger != expected ||
        second.kind != XVALUE_POINTER || second.data.unsignedInteger != 0) goto done;
    xvalue* owned = xlValueBorrowCopyV1(first);
    ptr raw = NULL;
    if (owned && xrtValueGetPointer(owned, &raw) && raw == expected) result = 1;
    xrtValueRelease(owned);
done:
    if (!xlValueReadEndV1(&view)) result = 0;
    return result;
}

int64 read_view_object_cursor_probe(xvalue* input)
{
    XL_ValueReadV1 view = {0};
    XL_ValueReadObjectIterV1 iterator = {0}, keys = {0};
    XL_ValueBorrowV1 value;
    xstrview key;
    int64 result = 0;
    if (!xrtMemDebugFailAfter(0)) return 0;
    if (!xlValueReadBeginV1(xlValueBorrowV1(input), &view) || view.count != 2 ||
        !xlValueReadObjectIterBeginV1(&view, &iterator) ||
        !xlValueReadObjectIterBeginV1(&view, &keys)) goto done;
    if (xlValueReadObjectIterNextV1(&iterator, &value, &key) != XVALUE_ITER_ITEM ||
        value.kind != XVALUE_INT || value.data.integer != 7 ||
        key.Size != 3 || memcmp(key.Data, "a\0b", 3)) goto done;
    const char* first = key.Data;
    if (xlValueReadObjectIterNextV1(&iterator, &value, &key) != XVALUE_ITER_ITEM ||
        value.kind != XVALUE_INT || value.data.integer != 13 ||
        key.Size != 4 || memcmp(key.Data, "last", 4)) goto done;
    if (xlValueReadObjectIterNextV1(&iterator, &value, &key) != XVALUE_ITER_END ||
        value.ref || value.kind != XVALUE_NULL || key.Data || key.Size) goto done;
    if (xlValueReadObjectIterNextV1(&keys, NULL, &key) != XVALUE_ITER_ITEM ||
        key.Data != first || key.Size != 3) goto done;
    if (xrtMemDebugFailTriggered() || xrtGetError()) goto done;
    result = 1;
done:
    xrtMemDebugFailClear();
    if (!xlValueReadEndV1(&view)) return 0;
    if (result && (xlValueReadObjectIterNextV1(&keys, NULL, &key) != XVALUE_ITER_ERROR ||
        key.Data || key.Size || !xrtGetError())) result = 0;
    xrtClearError();
    return result;
}

int64 read_view_wire_cursor_probe(void)
{
    xvalue* object = xrtValueObject();
    if (!object) return 0;
    bool created = xrtValueObjectSetNew(object, (xstrview){"a\0b", 3}, xrtValueInt(7)) &&
        xrtValueObjectSetNew(object, (xstrview){"last", 4}, xrtValueInt(13));
    int64 result = created ? read_view_object_cursor_probe(object) : 0;
    xrtValueRelease(object);
    return result;
}

int64 read_view_key_only_probe(xvalue* input)
{
    XL_ValueReadV1 view = {0};
    XL_ValueReadObjectIterV1 cursor = {0};
    XL_ValueBorrowV1 value;
    xstrview key;
    int64 result = 0;
    if (!xlValueReadBeginV1(xlValueBorrowV1(input), &view) || view.count != 3 ||
        !xlValueReadObjectIterBeginV1(&view, &cursor)) goto done;
    if (xlValueReadObjectIterNextV1(&cursor, NULL, &key) != XVALUE_ITER_ITEM ||
        key.Size != 1 || key.Data[0] != 'a' || xrtGetError()) goto done;
    /* char has no native leaf decoder in V1. Checking the key need not decode it. */
    if (xlValueReadObjectIterNextV1(&cursor, &value, &key) != XVALUE_ITER_ERROR ||
        value.kind != XVALUE_NULL || value.ref || key.Data || key.Size ||
        !xrtGetError() || xrtErrorKind(xrtGetError()) != XERR_TYPE) goto done;
    xrtClearError();
    if (xlValueReadObjectIterNextV1(&cursor, NULL, &key) != XVALUE_ITER_ITEM ||
        key.Size != 1 || key.Data[0] != 'c' || xrtGetError()) goto done;
    result = 1;
done:
    xrtClearError();
    if (!xlValueReadEndV1(&view)) result = 0;
    return result;
}
