#ifndef XL6_XMQTT_STORE_STATE_INTERNAL_H
#define XL6_XMQTT_STORE_STATE_INTERNAL_H

#include "xlang_xmqtt_store_state.h"

const xmqttstorestate* xl6XmqttStoreStateReadBegin(XL6XmqttStoreState* value);
void xl6XmqttStoreStateReadEnd(XL6XmqttStoreState* value);
xmqttstorestate* xl6XmqttStoreStateTransferBegin(XL6XmqttStoreState* value);
void xl6XmqttStoreStateTransferFinish(XL6XmqttStoreState* value, bool consumed);
void xl6XmqttProjectStoreInfo(const xmqttstorestateinfo* native, XL6XmqttStoreStateInfo* output);
void xl6XmqttProjectStoreView(const xmqttstoreview* native, XL6XmqttStoreView* output);

#endif
