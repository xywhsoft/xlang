#include "property_reference.h"

static const xmqttproperty properties[] = {
    {XMQTT_PROPERTY_PAYLOAD_FORMAT, XMQTT_PROPERTY_BYTE, {.Number = 0}},
    {XMQTT_PROPERTY_USER, XMQTT_PROPERTY_STRING_PAIR, {.Pair = {{"n", 1}, {"a", 1}}}},
    {XMQTT_PROPERTY_USER, XMQTT_PROPERTY_STRING_PAIR, {.Pair = {{"n", 1}, {"b", 1}}}},
    {XMQTT_PROPERTY_CORRELATION_DATA, XMQTT_PROPERTY_BINARY, {.Binary = {(cbytes)"\xff\0", 2}}}
};

int64 xmqttPropertyBenchRead(int count, xbytesview input)
{
    int64 passed = 0;
    for (int i = 0; i < count; ++i) {
        xmqttproperty storage[4];
        xmqttpropertydocument doc;
        xmqttpropertystatus status = xmqttPropertiesRead(input, XMQTT_PROPERTIES_PUBLISH,
            XMQTT_CLIENT_TO_SERVER, NULL, storage, 4, &doc);
        passed += status == XMQTT_PROPERTIES_DONE && doc.Count == 4 && doc.Consumed == 22;
    }
    return passed;
}

int64 xmqttPropertyBenchSize(int count)
{
    int64 passed = 0;
    for (int i = 0; i < count; ++i) {
        size_t required;
        passed += xmqttPropertiesSize(properties, 4, XMQTT_PROPERTIES_PUBLISH, XMQTT_CLIENT_TO_SERVER,
            NULL, &required) && required == 22;
    }
    return passed;
}

int64 xmqttPropertyBenchWrite(int count, void* output, size_t capacity)
{
    int64 passed = 0;
    for (int i = 0; i < count; ++i) {
        size_t written;
        passed += xmqttPropertiesWrite(output, capacity, properties, 4, XMQTT_PROPERTIES_PUBLISH,
            XMQTT_CLIENT_TO_SERVER, NULL, &written) && written == 22;
    }
    return passed;
}
