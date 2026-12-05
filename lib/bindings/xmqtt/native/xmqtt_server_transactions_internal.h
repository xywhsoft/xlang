#ifndef XLANG_XMQTT_SERVER_TRANSACTIONS_INTERNAL_H
#define XLANG_XMQTT_SERVER_TRANSACTIONS_INTERNAL_H

#include "xlang_xmqtt_server_transactions.h"

typedef struct XL6XmqttServerSessionHook {
    xatomic32 installed;
    XL6XmqttServerSessionSubmit submit;
    void* data;
    XL6XmqttClientCallbackOwner owner;
} XL6XmqttServerSessionHook;

bool xl6XmqttServerSubmitReset(xmqttserversessionresetticket*, xstrview, void*);
bool xl6XmqttServerSubmitSession(xmqttserversessionticket*, xmqttserversessionoperation, xstrview, uint16, void*);
bool xl6XmqttServerSubmitTransaction(xmqttserversessionticket*, const xmqttservertransaction*, void*);

#endif
