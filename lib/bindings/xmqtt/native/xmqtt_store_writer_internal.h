#ifndef XL6_XMQTT_STORE_WRITER_INTERNAL_H
#define XL6_XMQTT_STORE_WRITER_INTERNAL_H

#include "xlang_xmqtt_store_writer.h"

xmqttstorewrite* xl6XmqttStoreWriterClaimClient(XL6XmqttStoreWriter* writer);
void xl6XmqttStoreWriterReleaseClient(XL6XmqttStoreWriter* writer);

#endif
