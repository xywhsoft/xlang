#include "xlang_xmqtt_store_delta.h"

struct XL6XmqttStoreDelta {
    xmqttstoredelta* rows;
    xmqttstoredelta* scratch;
    xmqttproperty* properties;
    xvalue** owners;
    xvalue* encoded;
    xerror* error;
    size_t count, encodedCount, capacity, propertyCapacity;
    bool active, failed;
};

_Static_assert(_Alignof(XL6XmqttStoreDelta) >= _Alignof(xmqttstoredelta), "delta allocation alignment");
_Static_assert(_Alignof(xmqttstoredelta) >= _Alignof(xvalue*), "delta owner alignment");
_Static_assert(_Alignof(xvalue*) >= _Alignof(xmqttproperty), "delta property alignment");

static bool deltaError(xerrkind kind, cstr message)
{
    xrtSetErrorInfo(kind, "xlang.xmqtt.store_delta", 1, message);
    return false;
}

static bool allowClose(void* raw)
{
    const XL6XmqttStoreDelta* value = raw;
    return !value->active || deltaError(XERR_STATE, "MQTT store delta batch is in use");
}

static void clearRows(XL6XmqttStoreDelta* value)
{
    for (size_t i = value->encodedCount; i < value->count; ++i) xrtValueRelease(value->owners[i]);
    xrtValueRelease(value->encoded);
    value->encoded = NULL;
    value->count = value->encodedCount = 0;
}

static bool begin(XL6XmqttStoreDelta* value)
{
    if (!allowClose(value)) return false;
    value->active = true;
    return true;
}

static int finish(XL6XmqttStoreDelta* value, xerror* previous, xmqttstoredeltastatus status)
{
    xerror* current = NULL;
    if (!xrtTrySwapErrorTake(previous, &current)) {
        current = xrtTakeError();
        xrtSetErrorTake(previous);
    }
    xrtErrorFree(value->error);
    value->error = current;
    value->failed = status < 0;
    value->active = false;
    return status;
}

static bool trace(const void* raw, XL6_ModuleOwnershipVisit visit, void* user)
{
    const XL6XmqttStoreDelta* value = raw;
    if (value->encoded && !visit(xrtValueOwnership(value->encoded), user)) return false;
    for (size_t i = value->encodedCount; i < value->count; ++i) {
        if (!visit(xrtValueOwnership(value->owners[i]), user)) return false;
    }
    return true;
}

void xl6XmqttStoreDeltaRollback(XL6XmqttStoreDelta* value) { xrtFree(value); }

bool xl6XmqttStoreDeltaClear(XL6XmqttStoreDelta* value)
{
    if (!begin(value)) return false;
    xrtownershipscope mutation = {0};
    bool ok = xrtOwnershipMutationBegin(&mutation);
    if (ok) {
        clearRows(value);
        ok = xrtOwnershipScopeEnd(&mutation);
        xrtErrorFree(value->error);
        value->error = NULL;
        value->failed = false;
    }
    value->active = false;
    return ok;
}

static bool destroy(void* raw)
{
    if (!xl6XmqttStoreDeltaClear(raw)) return false;
    xl6XmqttStoreDeltaRollback(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XmqttStoreDeltaPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xmqtt.store_delta", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroy, .TraceRaw = trace, .RequestClose = allowClose,
    .flags = XL6_FOREIGN_VIEW_DESTROY_REPORTS_FAILURE | XL6_FOREIGN_VIEW_CONTINUABLE_FINALIZE
};

int xl6XmqttStoreDeltaOpen(size_t capacity, size_t propertyCapacity, XL6XmqttStoreDelta** output)
{
    *output = NULL;
    const size_t rowBytes = 2 * sizeof(xmqttstoredelta) + sizeof(xvalue*);
    size_t bytes = sizeof(XL6XmqttStoreDelta);
    if (capacity > (SIZE_MAX - bytes) / rowBytes) {
        deltaError(XERR_RANGE, "MQTT store delta row size overflows");
        return -1;
    }
    bytes += capacity * rowBytes;
    if (propertyCapacity > (SIZE_MAX - bytes) / sizeof(xmqttproperty)) {
        deltaError(XERR_RANGE, "MQTT store delta property scratch size overflows");
        return -1;
    }
    XL6XmqttStoreDelta* value = xrtMalloc(bytes + propertyCapacity * sizeof(xmqttproperty));
    if (!value) return -1;
    *value = (XL6XmqttStoreDelta){.capacity = capacity, .propertyCapacity = propertyCapacity};
    if (capacity) {
        value->rows = (xmqttstoredelta*)(value + 1);
        value->scratch = value->rows + capacity;
        value->owners = (xvalue**)(value->scratch + capacity);
    }
    if (propertyCapacity) value->properties = (xmqttproperty*)((unsigned char*)value + bytes);
    *output = value;
    return 0;
}

bool xl6XmqttStoreDeltaAdd(XL6XmqttStoreDelta* value, const XL6XmqttStoreOperation* op, xvalue* data)
{
    if (!allowClose(value)) return false;
    if (value->count == value->capacity) return deltaError(XERR_RANGE, "MQTT store delta batch is full");
    xbytesview bytes;
    if (!xrtValueGetBytes(data, &bytes)) return deltaError(XERR_TYPE, "expected MQTT store delta bytes");
    xrtownershipscope mutation = {0};
    if (!xrtOwnershipMutationBegin(&mutation)) return false;
    xvalue* retained = xrtValueRetain(data);
    if (retained) {
        size_t i = value->count++;
        value->owners[i] = retained;
        value->rows[i] = (xmqttstoredelta){op->Type, op->Flags, op->Reason, op->Identifier, op->Expiry,
            op->Epoch, op->Key, op->WallMilliseconds, bytes};
    }
    return xrtOwnershipScopeEnd(&mutation) && retained;
}

size_t xl6XmqttStoreDeltaCount(const XL6XmqttStoreDelta* value) { return value->count; }

static const xmqttstoredelta* at(const XL6XmqttStoreDelta* value, size_t index)
{
    if (index < value->count) return &value->rows[index];
    deltaError(XERR_RANGE, "MQTT store delta index is out of range");
    return NULL;
}

int xl6XmqttStoreDeltaAt(const XL6XmqttStoreDelta* value, size_t index, XL6XmqttStoreOperationInfo* output)
{
    const xmqttstoredelta* row = at(value, index);
    if (!row) return 0;
    *output = (XL6XmqttStoreOperationInfo){{row->Type, row->Flags, row->Reason, row->Identifier, row->Expiry,
        row->Epoch, row->Key, row->WallMilliseconds}, row->Data.Size};
    return 1;
}

xvalue* xl6XmqttStoreDeltaCopyData(const XL6XmqttStoreDelta* value, size_t index)
{
    const xmqttstoredelta* row = at(value, index);
    return row ? xrtValueBytes(row->Data) : NULL;
}

int xl6XmqttStoreDeltaRead(XL6XmqttStoreDelta* value, xvalue* input, const xmqttstoredeltaconfig* config)
{
    if (!begin(value)) return XMQTT_STORE_DELTA_ERROR;
    xerror* previous = xrtTakeError();
    xbytesview bytes;
    xmqttstoredeltadocument document;
    if (!xrtValueGetBytes(input, &bytes)) {
        deltaError(XERR_TYPE, "expected MQTT store delta bytes");
        return finish(value, previous, XMQTT_STORE_DELTA_ERROR);
    }
    xmqttstoredeltastatus status = xmqttStoreDeltaRead(config, bytes, value->scratch, value->capacity,
        value->properties, value->propertyCapacity, &document);
    if (status == XMQTT_STORE_DELTA_DONE) {
        xrtownershipscope mutation = {0};
        if (!xrtOwnershipMutationBegin(&mutation)) return finish(value, previous, XMQTT_STORE_DELTA_ERROR);
        xvalue* encoded = document.Count ? xrtValueRetain(input) : NULL;
        if (encoded || !document.Count) {
            clearRows(value);
            xmqttstoredelta* rows = value->rows;
            value->rows = value->scratch;
            value->scratch = rows;
            value->encoded = encoded;
            value->count = value->encodedCount = document.Count;
        } else status = XMQTT_STORE_DELTA_ERROR;
        (void)xrtOwnershipScopeEnd(&mutation);
    }
    return finish(value, previous, status);
}

int xl6XmqttStoreDeltaSize(XL6XmqttStoreDelta* value, const xmqttstoredeltaconfig* config, size_t* required)
{
    if (!begin(value)) return XMQTT_STORE_DELTA_ERROR;
    xerror* previous = xrtTakeError();
    return finish(value, previous, xmqttStoreDeltaSize(config, value->rows, value->count,
        value->properties, value->propertyCapacity, required));
}

int xl6XmqttStoreDeltaWrite(XL6XmqttStoreDelta* value, void* output, size_t capacity,
    const xmqttstoredeltaconfig* config, size_t* written)
{
    if (!begin(value)) return XMQTT_STORE_DELTA_ERROR;
    xerror* previous = xrtTakeError();
    return finish(value, previous, xmqttStoreDeltaWrite(config, value->rows, value->count,
        value->properties, value->propertyCapacity, output, capacity, written));
}

bool xl6XmqttStoreDeltaRaiseError(XL6XmqttStoreDelta* value)
{
    if (!allowClose(value)) return false;
    xerror* error = value->error;
    bool failed = value->failed;
    value->error = NULL;
    value->failed = false;
    if (error) xrtSetErrorTake(error);
    return !failed;
}
