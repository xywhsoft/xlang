#include "online_checkpoint_peer.h"

bool xmqttTestFailCheckpointAdmission(XL6XmqttStoreWriter* writer, const mqttExampleCompactConfig* config,
    XL6XmqttCheckpointCommit* output)
{
    if (!xrtMemDebugFailAfter(0)) return false;
    xmqttjournaladmission status = xl6XmqttStoreWriterCheckpoint(writer, config, output, -1);
    bool injected = xrtMemDebugFailTriggered();
    xrtMemDebugFailClear();
    return injected && status == XMQTT_JWORK_ERROR;
}
