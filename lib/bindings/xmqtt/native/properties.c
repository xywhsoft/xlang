#include "xlang_xmqtt_properties.h"

typedef struct PropertyOwners {
    xvalue* First;
    xvalue* Second;
} PropertyOwners;

struct XL6XmqttProperties {
    xmqttproperty* rows;
    xmqttproperty* scratch;
    PropertyOwners* owners;
    xvalue* input;
    xerror* readError;
    size_t inputCount;
    size_t count;
    size_t capacity;
    const void* active;
    bool readFailed;
};

_Static_assert(_Alignof(XL6XmqttProperties) >= _Alignof(xmqttproperty), "property row alignment");
_Static_assert(_Alignof(xmqttproperty) >= _Alignof(PropertyOwners), "property owner alignment");

static bool propertyError(xerrkind kind, int32 code, cstr message)
{
    xrtSetErrorInfo(kind, "xrt.mqtt", code, message);
    return false;
}

static bool allowClose(void* raw)
{
    XL6XmqttProperties* table = raw;
    return !table->active || propertyError(XERR_STATE, XMQTT_PROPERTY_ARGUMENT, "MQTT property operation is active");
}

static bool begin(XL6XmqttProperties* table)
{
    if (!allowClose(table)) return false;
    table->active = table;
    return true;
}

/* Only immutable byte Values are retained. Their native view stays valid until
 * its owner is removed, and every retained edge is visible to the host. */
static void clearRows(XL6XmqttProperties* table)
{
    for (size_t i = table->inputCount; i < table->count; ++i) {
        xrtValueRelease(table->owners[i].First);
        xrtValueRelease(table->owners[i].Second);
        table->owners[i] = (PropertyOwners){0};
    }
    xrtValueRelease(table->input);
    table->input = NULL;
    table->inputCount = 0;
    table->count = 0;
}

static bool visitOwner(xvalue* owner, XL6_ModuleOwnershipVisit visit, void* user)
{
    return !owner || visit(xrtValueOwnership(owner), user);
}

static bool trace(const void* raw, XL6_ModuleOwnershipVisit visit, void* user)
{
    const XL6XmqttProperties* table = raw;
    if (!visitOwner(table->input, visit, user)) return false;
    for (size_t i = table->inputCount; i < table->count; ++i) {
        if (!visitOwner(table->owners[i].First, visit, user) || !visitOwner(table->owners[i].Second, visit, user))
            return false;
    }
    return true;
}

void xl6XmqttPropertiesRollback(XL6XmqttProperties* table)
{
    xrtFree(table);
}

static bool destroy(void* raw)
{
    XL6XmqttProperties* table = raw;
    if (!begin(table)) return false;
    xrtownershipscope mutation = {0};
    if (!xrtOwnershipMutationBegin(&mutation)) {
        table->active = NULL;
        return false;
    }
    clearRows(table);
    (void)xrtOwnershipScopeEnd(&mutation);
    xrtErrorFree(table->readError);
    xl6XmqttPropertiesRollback(table);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XmqttPropertiesPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xmqtt.properties", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroy, .TraceRaw = trace, .RequestClose = allowClose,
    .flags = XL6_FOREIGN_VIEW_DESTROY_REPORTS_FAILURE | XL6_FOREIGN_VIEW_CONTINUABLE_FINALIZE
};

int xl6XmqttPropertiesOpen(size_t capacity, XL6XmqttProperties** output)
{
    *output = NULL;
    const size_t rowBytes = 2 * sizeof(xmqttproperty) + sizeof(PropertyOwners);
    if (capacity > (SIZE_MAX - sizeof(XL6XmqttProperties)) / rowBytes) {
        propertyError(XERR_RANGE, XMQTT_PROPERTY_CAPACITY, "MQTT property storage size overflows");
        return -1;
    }
    XL6XmqttProperties* table = xrtMalloc(sizeof(*table) + capacity * rowBytes);
    if (!table) return -1;
    *table = (XL6XmqttProperties){.capacity = capacity};
    if (capacity) {
        /* Two contiguous native vectors and their ownership slots are distinct
         * aligned regions in one allocation. Unused slots stay untouched. */
        unsigned char* storage = (unsigned char*)table + sizeof(*table);
        size_t bytes = capacity * sizeof(xmqttproperty);
        table->rows = (xmqttproperty*)storage;
        table->scratch = (xmqttproperty*)(storage + bytes);
        table->owners = (PropertyOwners*)(storage + 2 * bytes);
    }
    *output = table;
    return 0;
}

bool xl6XmqttPropertiesClear(XL6XmqttProperties* table)
{
    if (!begin(table)) return false;
    xrtownershipscope mutation = {0};
    bool ok = xrtOwnershipMutationBegin(&mutation);
    if (ok) {
        clearRows(table);
        ok = xrtOwnershipScopeEnd(&mutation);
    }
    if (ok) {
        xrtErrorFree(table->readError);
        table->readError = NULL;
        table->readFailed = false;
    }
    table->active = NULL;
    return ok;
}

static bool getBytes(const xvalue* value, xbytesview* bytesView)
{
    return xrtValueGetBytes(value, bytesView) || propertyError(XERR_TYPE, XMQTT_PROPERTY_ARGUMENT, "expected MQTT byte value");
}

static bool publishRead(XL6XmqttProperties* table, xvalue* input, size_t count)
{
    xvalue* retained = count ? xrtValueRetain(input) : NULL;
    if (count && !retained) return false;
    xrtownershipscope mutation = {0};
    if (!xrtOwnershipMutationBegin(&mutation)) {
        xrtValueRelease(retained);
        return false;
    }
    clearRows(table);
    xmqttproperty* previous = table->rows;
    table->rows = table->scratch;
    table->scratch = previous;
    table->input = retained;
    table->inputCount = count;
    table->count = count;
    /* This scope was opened here and is still the innermost scope. */
    (void)xrtOwnershipScopeEnd(&mutation);
    return true;
}

void xl6XmqttPropertiesRead(XL6XmqttProperties* table, xvalue* input, xmqttpropertyscope scope,
    xmqttdirection direction, const xmqttpropertyconfig* config, XL6XmqttPropertyReport* report)
{
    if (!begin(table)) return;
    xerror* earlier = xrtTakeError();
    xbytesview bytesView;
    xmqttpropertydocument native;
    xmqttpropertystatus status = XMQTT_PROPERTIES_LOCAL_ERROR;
    if (getBytes(input, &bytesView)) {
        status = xmqttPropertiesRead(bytesView, scope, direction, config, table->scratch, table->capacity, &native);
        if (status == XMQTT_PROPERTIES_DONE && !publishRead(table, input, native.Count))
            status = XMQTT_PROPERTIES_LOCAL_ERROR;
    }
    xrtErrorFree(table->readError);
    table->readError = xrtTakeError();
    table->readFailed = status < XMQTT_PROPERTIES_MORE;
    *report = (XL6XmqttPropertyReport){.Status = status};
    if (status == XMQTT_PROPERTIES_DONE) {
        report->Count = native.Count;
        report->Consumed = native.Consumed;
        report->Raw = xl6XmqttRange(bytesView, native.Raw.Data, native.Raw.Size);
    }
    if (table->readError) {
        report->ErrorKind = xrtErrorKind(table->readError);
        report->ErrorCode = xrtErrorCode(table->readError);
    }
    table->active = NULL;
    xrtSetErrorTake(earlier);
}

bool xl6XmqttPropertiesRaiseReadError(XL6XmqttProperties* table)
{
    if (!allowClose(table)) return false;
    bool failed = table->readFailed;
    xerror* error = table->readError;
    table->readFailed = false;
    table->readError = NULL;
    if (error) xrtSetErrorTake(error);
    return !failed;
}

size_t xl6XmqttPropertiesCount(const XL6XmqttProperties* table)
{
    return table->count;
}

static const xmqttproperty* getRow(const XL6XmqttProperties* table, size_t index)
{
    if (index < table->count) return &table->rows[index];
    propertyError(XERR_RANGE, XMQTT_PROPERTY_ARGUMENT, "MQTT property index is out of range");
    return NULL;
}

static xbytesview textBytes(xstrview text)
{
    return (xbytesview){(cbytes)text.Data, text.Size};
}

xbytesview xl6XmqttPropertyField(const xmqttproperty* row, bool second)
{
    static const unsigned char empty = 0;
    xbytesview bytesView;
    if (row->Type == XMQTT_PROPERTY_STRING_PAIR) bytesView = textBytes(second ? row->Value.Pair.Value : row->Value.Pair.Name);
    else if (!second && row->Type == XMQTT_PROPERTY_STRING) bytesView = textBytes(row->Value.Text);
    else if (!second && row->Type == XMQTT_PROPERTY_BINARY) bytesView = row->Value.Binary;
    else return (xbytesview){0};
    if (!bytesView.Data) bytesView.Data = &empty;
    return bytesView;
}

void xl6XmqttProjectProperty(const xmqttproperty* row, xbytesview input, XL6XmqttProperty* output)
{
    *output = (XL6XmqttProperty){.Id = row->Id, .Type = row->Type};
    if (row->Type <= XMQTT_PROPERTY_VARIABLE) {
        output->Number = row->Value.Number;
    } else {
        xbytesview first = xl6XmqttPropertyField(row, false);
        xbytesview second = xl6XmqttPropertyField(row, true);
        if (input.Data) {
            output->First = xl6XmqttRange(input, first.Data, first.Size);
            if (second.Data) output->Second = xl6XmqttRange(input, second.Data, second.Size);
        } else {
            output->First.Size = first.Size;
            output->Second.Size = second.Size;
        }
    }
}

int xl6XmqttPropertiesAt(const XL6XmqttProperties* table, size_t index, XL6XmqttProperty* output)
{
    const xmqttproperty* row = getRow(table, index);
    if (!row) return 0;
    xbytesview input = {0};
    if (row->Type > XMQTT_PROPERTY_VARIABLE && index < table->inputCount && !getBytes(table->input, &input)) return 0;
    xl6XmqttProjectProperty(row, input, output);
    return 1;
}

xbytesview xl6XmqttPropertiesFirst(const XL6XmqttProperties* table, size_t index)
{
    const xmqttproperty* row = getRow(table, index);
    return row ? xl6XmqttPropertyField(row, false) : (xbytesview){0};
}

xbytesview xl6XmqttPropertiesSecond(const XL6XmqttProperties* table, size_t index)
{
    const xmqttproperty* row = getRow(table, index);
    return row ? xl6XmqttPropertyField(row, true) : (xbytesview){0};
}

bool xl6XmqttPropertiesBorrow(XL6XmqttProperties* table, xmqttpropertylist* rows)
{
    if (!begin(table)) return false;
    *rows = (xmqttpropertylist){table->rows, table->count};
    return true;
}

void xl6XmqttPropertiesEndBorrow(XL6XmqttProperties* table)
{
    table->active = NULL;
}

bool xl6XmqttPropertiesBorrowBatch(XL6XmqttProperties* table, const void* batch, xmqttpropertylist* rows)
{
    if (table->active != batch && !begin(table)) return false;
    table->active = batch;
    *rows = (xmqttpropertylist){table->rows, table->count};
    return true;
}

void xl6XmqttPropertiesEndBatch(XL6XmqttProperties* table, const void* batch)
{
    if (table->active == batch) table->active = NULL;
}

/* Called after native validation, while the table is borrowed. Each nonzero
 * ID denotes a known, present, singleton text property with nonempty data. */
void xl6XmqttPropertiesFindTextOwners(const XL6XmqttProperties* table, const xmqttpropertyid* ids,
    xvalue** owners, size_t count)
{
    for (size_t j = 0; j < count; ++j) owners[j] = ids[j] ? table->input : NULL;
    for (size_t i = table->inputCount; i < table->count; ++i) {
        const xmqttproperty* row = &table->rows[i];
        if (row->Type != XMQTT_PROPERTY_STRING) continue;
        for (size_t j = 0; j < count; ++j)
            if (row->Id == ids[j]) owners[j] = table->owners[i].First;
    }
}

static bool append(XL6XmqttProperties* table, xmqttproperty property, xvalue* first, xvalue* second)
{
    if (!begin(table)) return false;
    bool ok = false;
    PropertyOwners held = {0};
    if (table->count == table->capacity) {
        propertyError(XERR_RANGE, XMQTT_PROPERTY_CAPACITY, "MQTT property storage is full");
    } else if ((!first || (held.First = xrtValueRetain(first))) && (!second || (held.Second = xrtValueRetain(second)))) {
        xrtownershipscope mutation = {0};
        if (xrtOwnershipMutationBegin(&mutation)) {
            table->rows[table->count] = property;
            table->owners[table->count++] = held;
            held = (PropertyOwners){0};
            ok = xrtOwnershipScopeEnd(&mutation);
        }
    }
    xrtValueRelease(held.First);
    xrtValueRelease(held.Second);
    table->active = NULL;
    return ok;
}

bool xl6XmqttPropertiesAddNumber(XL6XmqttProperties* table, xmqttpropertyid id, xmqttpropertytype type, uint32 number)
{
    if (type < XMQTT_PROPERTY_BYTE || type > XMQTT_PROPERTY_VARIABLE)
        return propertyError(XERR_ARGUMENT, XMQTT_PROPERTY_ARGUMENT, "expected numeric MQTT property type");
    return append(table, (xmqttproperty){id, type, {.Number = number}}, NULL, NULL);
}

bool xl6XmqttPropertiesAddText(XL6XmqttProperties* table, xmqttpropertyid id, xvalue* value)
{
    xbytesview input;
    return getBytes(value, &input) && append(table,
        (xmqttproperty){id, XMQTT_PROPERTY_STRING, {.Text = {(cstr)input.Data, input.Size}}}, value, NULL);
}

bool xl6XmqttPropertiesAddBinary(XL6XmqttProperties* table, xmqttpropertyid id, xvalue* value)
{
    xbytesview input;
    return getBytes(value, &input) && append(table,
        (xmqttproperty){id, XMQTT_PROPERTY_BINARY, {.Binary = input}}, value, NULL);
}

bool xl6XmqttPropertiesAddPair(XL6XmqttProperties* table, xmqttpropertyid id, xvalue* name, xvalue* value)
{
    xbytesview first, second;
    if (!getBytes(name, &first) || !getBytes(value, &second)) return false;
    xmqttstringpair pair = {{(cstr)first.Data, first.Size}, {(cstr)second.Data, second.Size}};
    return append(table, (xmqttproperty){id, XMQTT_PROPERTY_STRING_PAIR, {.Pair = pair}}, name, value);
}

int xl6XmqttPropertiesSize(XL6XmqttProperties* table, xmqttpropertyscope scope, xmqttdirection direction,
    const xmqttpropertyconfig* config, size_t* required)
{
    if (!begin(table)) return 0;
    bool ok = xmqttPropertiesSize(table->rows, table->count, scope, direction, config, required);
    table->active = NULL;
    return ok;
}

int xl6XmqttPropertiesWrite(XL6XmqttProperties* table, void* output, size_t capacity,
    xmqttpropertyscope scope, xmqttdirection direction, const xmqttpropertyconfig* config, size_t* written)
{
    if (!begin(table)) return 0;
    bool ok = xmqttPropertiesWrite(output, capacity, table->rows, table->count, scope, direction, config, written);
    table->active = NULL;
    return ok;
}
