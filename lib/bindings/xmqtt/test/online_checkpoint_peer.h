#ifndef XL6_XMQTT_ONLINE_CHECKPOINT_PEER_H
#define XL6_XMQTT_ONLINE_CHECKPOINT_PEER_H

#include "xlang_xmqtt_online_checkpoint.h"
#include "xlang_xmqtt_store_writer.h"

bool xmqttTestFailCheckpointAdmission(XL6XmqttStoreWriter* writer, const mqttExampleCompactConfig* config,
    XL6XmqttCheckpointCommit* output);
bool xmqttTestFailCheckpointCallbackAdmission(XL6XmqttStoreWriter* writer, XL6XmqttCheckpointCommit* output,
    uint64 budget);

#endif
