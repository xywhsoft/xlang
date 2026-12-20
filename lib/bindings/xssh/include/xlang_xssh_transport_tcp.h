#ifndef XLANG_XSSH_TRANSPORT_TCP_H
#define XLANG_XSSH_TRANSPORT_TCP_H

#include "xlang_xssh_transport_core.h"

typedef struct XL6SshTransportTcp XL6SshTransportTcp;
typedef XL6SshTransportTcp* XL6SshTransportTcpScope;
extern const XL6_ForeignViewDescriptorV1 xl6SshTransportTcpPolicy;

size_t xl6SshTcpLimit(const xsshtransporttcp* transport, size_t limit);
int xl6SshTcpAppend(xnetbuf* queue, size_t limit, const void* input, size_t length, const XL6SshRange* range);
void xl6SshTransportTcpConfigInit(uint32 role, bool* ok, xsshtransporttcpconfig* output);
int xl6SshTransportTcpInit(const xsshtransporttcpconfig* config, double timer, size_t limit, XL6SshTransportTcp** output);
int xl6SshTransportTcpDefault(uint32 role, double timer, size_t limit, XL6SshTransportTcp** output);
void xl6SshTransportTcpDrop(XL6SshTransportTcp* self);
void xl6SshTransportTcpClear(XL6SshTransportTcp* self);
void xl6SshTransportTcpCoreConst(XL6SshTransportTcp* self, xsshtransportstate* state);
void xl6SshTransportTcpBudget(XL6SshTransportTcp* self, xsshrekeystate* state);
bool xl6SshTransportTcpCore(XL6SshTransportTcp* self);
bool xl6SshTransportTcpKexComplete(XL6SshTransportTcp* self);
bool xl6SshTransportTcpKexReplyNeeded(XL6SshTransportTcp* self);
bool xl6SshTransportTcpReadKeysPending(XL6SshTransportTcp* self);
bool xl6SshTransportTcpWriteKeysPending(XL6SshTransportTcp* self);
bool xl6SshTransportTcpCanApplication(XL6SshTransportTcp* self, uint32 direction);
uint32 xl6SshTransportTcpReadSequence(XL6SshTransportTcp* self);
uint32 xl6SshTransportTcpWriteSequence(XL6SshTransportTcp* self);
int xl6SshTransportTcpKexConfigure(XL6SshTransportTcp* self, const void* client, size_t clientSize,
    const void* server, size_t serverSize, const XL6SshKexSelection* selection, const xsshtransportkexrules* rules);
int xl6SshTransportTcpSetReadAesGcm(XL6SshTransportTcp* self, xbytesview key, xbytesview iv, double timer);
int xl6SshTransportTcpSetWriteAesGcm(XL6SshTransportTcp* self, xbytesview key, xbytesview iv, double timer);

size_t xl6SshTransportTcpInputSize(XL6SshTransportTcp* self);
size_t xl6SshTransportTcpInputLimit(XL6SshTransportTcp* self);
int xl6SshTransportTcpFeed(XL6SshTransportTcp* self, const void* input, size_t length, const XL6SshRange* range);
uint32 xl6SshTransportTcpReadPending(XL6SshTransportTcp* self);
uint32 xl6SshTransportTcpWritePending(XL6SshTransportTcp* self);
int xl6SshTransportTcpIdentificationPrepare(XL6SshTransportTcp* self, xstrview banner);
int xl6SshTransportTcpIdentificationReadPrepare(XL6SshTransportTcp* self, XL6SshRange* banner);
int xl6SshTransportTcpWritePrepare(XL6SshTransportTcp* self, const void* input, size_t length,
    const XL6SshRange* range, double timer);
int xl6SshTransportTcpWritePrepareWithPadding(XL6SshTransportTcp* self, xbytesview payload,
    double timer, XL6SshPadProc callback, void* user);
int xl6SshTransportTcpWriteSubmit(XL6SshTransportTcp* self, xvalue* transport, double timer, uint32* decision);
int xl6SshTransportTcpWriteAbort(XL6SshTransportTcp* self);
size_t xl6SshTransportTcpWriteSize(XL6SshTransportTcp* self);
int xl6SshTransportTcpReadInspect(XL6SshTransportTcp* self, xsshpacketneed* need);
int xl6SshTransportTcpReadPrepare(XL6SshTransportTcp* self, void* plain, size_t capacity,
    double timer, XL6SshPacketView* packet, bool* decoded);
int xl6SshTransportTcpCopyInput(XL6SshTransportTcp* self, void* data, size_t capacity,
    const XL6SshRange* range, size_t* required);
int xl6SshTransportTcpReadCommit(XL6SshTransportTcp* self, double timer, uint32* decision);
int xl6SshTransportTcpReadAbort(XL6SshTransportTcp* self);

static inline int xl6SshTransportTcpFeedAll(XL6SshTransportTcp* self, const void* input, size_t length)
{
    return xl6SshTransportTcpFeed(self, input, length, NULL);
}

static inline int xl6SshTransportTcpWritePrepareAll(XL6SshTransportTcp* self,
    const void* input, size_t length, double timer)
{
    return xl6SshTransportTcpWritePrepare(self, input, length, NULL, timer);
}

#endif
