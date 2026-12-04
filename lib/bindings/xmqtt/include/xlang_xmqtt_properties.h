#ifndef XLANG_XMQTT_PROPERTIES_H
#define XLANG_XMQTT_PROPERTIES_H

#include "xlang_xmqtt.h"
#include <__xl_runtime/xl6_foreign_view.h>

typedef struct XL6XmqttProperties XL6XmqttProperties;

typedef struct XL6XmqttProperty {
    xmqttpropertyid Id;
    xmqttpropertytype Type;
    uint32 Number;
    XL6XmqttByteRange First;
    XL6XmqttByteRange Second;
} XL6XmqttProperty;

typedef struct XL6XmqttPropertyReport {
    xmqttpropertystatus Status;
    size_t Count;
    size_t Consumed;
    XL6XmqttByteRange Raw;
    int ErrorKind;
    int32 ErrorCode;
} XL6XmqttPropertyReport;

extern const XL6_ForeignViewDescriptorV1 xl6XmqttPropertiesPolicy;

static inline int xl6XmqttPropertiesDefaults(xmqttpropertyconfig* output)
{
    return xmqttPropertiesConfigInit(output);
}

int xl6XmqttPropertiesOpen(size_t capacity, XL6XmqttProperties** output);
void xl6XmqttPropertiesRollback(XL6XmqttProperties* value);
bool xl6XmqttPropertiesClear(XL6XmqttProperties* value);
void xl6XmqttPropertiesRead(XL6XmqttProperties* value, xvalue* input, xmqttpropertyscope scope,
    xmqttdirection direction, const xmqttpropertyconfig* config, XL6XmqttPropertyReport* report);
bool xl6XmqttPropertiesRaiseReadError(XL6XmqttProperties* value);
size_t xl6XmqttPropertiesCount(const XL6XmqttProperties* value);
int xl6XmqttPropertiesAt(const XL6XmqttProperties* value, size_t index, XL6XmqttProperty* output);
xbytesview xl6XmqttPropertiesFirst(const XL6XmqttProperties* value, size_t index);
xbytesview xl6XmqttPropertiesSecond(const XL6XmqttProperties* value, size_t index);
bool xl6XmqttPropertiesAddNumber(XL6XmqttProperties* value, xmqttpropertyid id, xmqttpropertytype type, uint32 number);
bool xl6XmqttPropertiesAddText(XL6XmqttProperties* value, xmqttpropertyid id, xvalue* text);
bool xl6XmqttPropertiesAddBinary(XL6XmqttProperties* value, xmqttpropertyid id, xvalue* bytesValue);
bool xl6XmqttPropertiesAddPair(XL6XmqttProperties* value, xmqttpropertyid id, xvalue* name, xvalue* text);
int xl6XmqttPropertiesSize(XL6XmqttProperties* value, xmqttpropertyscope scope, xmqttdirection direction,
    const xmqttpropertyconfig* config, size_t* required);
int xl6XmqttPropertiesWrite(XL6XmqttProperties* value, void* output, size_t capacity,
    xmqttpropertyscope scope, xmqttdirection direction, const xmqttpropertyconfig* config, size_t* written);

/* Internal synchronous loans for the packet codecs. The calling binding pins
 * the language owners and ends every successful loan before returning. */
bool xl6XmqttPropertiesBorrow(XL6XmqttProperties* value, xmqttpropertylist* rows);
void xl6XmqttPropertiesEndBorrow(XL6XmqttProperties* value);
void xl6XmqttPropertiesFindTextOwners(const XL6XmqttProperties* value, const xmqttpropertyid* ids,
    xvalue** owners, size_t count);
xbytesview xl6XmqttPropertyField(const xmqttproperty* row, bool second);
void xl6XmqttProjectProperty(const xmqttproperty* row, xbytesview input, XL6XmqttProperty* output);

#endif
