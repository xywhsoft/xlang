#include "xlang_xssh_transport_tcp.h"
#include <xl_foreign_net.h>
#include <float.h>

size_t xl6SshTcpLimit(const xsshtransporttcp* transport, size_t limit)
{
    if (!limit) {
        uint64 maximum = (uint64)transport->Core.Codec.MaxPacketSize + 4u + XSSH_AES_GCM_TAG_SIZE;
        limit = maximum > SIZE_MAX ? SIZE_MAX : (size_t)maximum;
        if (limit < transport->MaxBannerBytes) limit = transport->MaxBannerBytes;
    }
    return limit;
}

int xl6SshTcpAppend(xnetbuf* queue, size_t limit, const void* input, size_t length, const XL6SshRange* range)
{
    xbytesview data;
    if (!xl6SshMessagePayload(input, length, range, &data)) return XSSH_ERROR_ARGUMENT;
    if (!data.Size) return XSSH_OK;
    size_t used = xrtNetBufSize(queue);
    if (used > limit || data.Size > limit - used) return XSSH_ERROR_SPACE;
    xnetwspan span;
    if (!xrtNetBufReserve(queue, data.Size, &span)) return XSSH_ERROR_SPACE;
    memcpy(span.Data, data.Data, data.Size);
    if (xrtNetBufCommit(queue, data.Size)) return XSSH_OK;
    (void)xrtNetBufCancel(queue);
    return XSSH_ERROR_STATE;
}

struct XL6SshTransportTcp {
    xsshtransporttcp value;
    xnetbuf input;
    size_t limit;
    bool ready;
    bool active;
};

void xl6SshTransportTcpConfigInit(uint32 role, bool* ok, xsshtransporttcpconfig* output)
{
    *output = (xsshtransporttcpconfig){0};
    *ok = xrtSshTransportTcpConfigInit(output, (xsshrole)role);
}

int xl6SshTransportTcpInit(const xsshtransporttcpconfig* config, double timer, size_t limit, XL6SshTransportTcp** output)
{
    *output = NULL;
    XL6SshTransportTcp* self = xrtCalloc(1, sizeof(*self));
    if (!self) return -1;
    /* The pinned xrtNetStreamSendBuffer accepts heap blocks off the stream's
     * worker. A thread-affine pool from the caller cannot be used here. */
    if (!xrtNetBufInit(&self->input, NULL) || !xrtSshTransportTcpInit(&self->value, NULL, config, timer)) {
        xrtNetBufClear(&self->input);
        xrtFree(self);
        if (!xrtGetError()) xrtSetErrorKind(XERR_ARGUMENT);
        return -1;
    }
    self->limit = xl6SshTcpLimit(&self->value, limit);
    self->ready = true;
    *output = self;
    return 0;
}

int xl6SshTransportTcpDefault(uint32 role, double timer, size_t limit, XL6SshTransportTcp** output)
{
    xsshtransporttcpconfig config;
    *output = NULL;
    if (!xrtSshTransportTcpConfigInit(&config, (xsshrole)role)) {
        xrtSetErrorKind(XERR_ARGUMENT);
        return -1;
    }
    return xl6SshTransportTcpInit(&config, timer, limit, output);
}

void xl6SshTransportTcpClear(XL6SshTransportTcp* self)
{
    if (!self->ready) return;
    self->ready = false;
    xrtSshTransportTcpClear(&self->value);
    xrtNetBufClear(&self->input);
    self->limit = 0;
}

void xl6SshTransportTcpDrop(XL6SshTransportTcp* self)
{
    if (!self) return;
    xl6SshTransportTcpClear(self);
    xrtFree(self);
}

/* Never export the nested transport pointer. A write may already contain
 * ciphertext, so do not let external core operations replace pending keys. */
static xsshtransportcore* idleTcpCore(XL6SshTransportTcp* self)
{
    if (!self->ready || self->value.ReadPending || self->value.WritePending) return NULL;
    return xrtSshTransportTcpCore(&self->value);
}

void xl6SshTransportTcpCoreConst(XL6SshTransportTcp* self, xsshtransportstate* state)
{
    const xsshtransportcore* core = xrtSshTransportTcpCoreConst(&self->value);
    *state = core ? core->State : (xsshtransportstate){0};
}

void xl6SshTransportTcpBudget(XL6SshTransportTcp* self, xsshrekeystate* state)
{
    const xsshtransportcore* core = xrtSshTransportTcpCoreConst(&self->value);
    *state = core ? core->Rekey : (xsshrekeystate){0};
}

bool xl6SshTransportTcpCore(XL6SshTransportTcp* self)
{
    xsshtransportcore* core = idleTcpCore(self);
    return core && xrtSshTransportCoreRekeyRequest(core);
}

bool xl6SshTransportTcpKexComplete(XL6SshTransportTcp* self)
{
    const xsshtransportcore* core = xrtSshTransportTcpCoreConst(&self->value);
    return core && xrtSshTransportCoreKexComplete(core);
}

bool xl6SshTransportTcpKexReplyNeeded(XL6SshTransportTcp* self)
{
    const xsshtransportcore* core = xrtSshTransportTcpCoreConst(&self->value);
    return core && xrtSshTransportCoreKexReplyNeeded(core);
}

bool xl6SshTransportTcpReadKeysPending(XL6SshTransportTcp* self)
{
    const xsshtransportcore* core = xrtSshTransportTcpCoreConst(&self->value);
    return core && xrtSshTransportCoreReadKeysPending(core);
}

bool xl6SshTransportTcpWriteKeysPending(XL6SshTransportTcp* self)
{
    const xsshtransportcore* core = xrtSshTransportTcpCoreConst(&self->value);
    return core && xrtSshTransportCoreWriteKeysPending(core);
}

bool xl6SshTransportTcpCanApplication(XL6SshTransportTcp* self, uint32 direction)
{
    const xsshtransportcore* core = xrtSshTransportTcpCoreConst(&self->value);
    return core && xrtSshTransportCoreCanApplication(core, (xsshtransportdirection)direction);
}

uint32 xl6SshTransportTcpReadSequence(XL6SshTransportTcp* self)
{
    const xsshtransportcore* core = xrtSshTransportTcpCoreConst(&self->value);
    return core ? core->Codec.ReadSequence : 0;
}

uint32 xl6SshTransportTcpWriteSequence(XL6SshTransportTcp* self)
{
    const xsshtransportcore* core = xrtSshTransportTcpCoreConst(&self->value);
    return core ? core->Codec.WriteSequence : 0;
}

int xl6SshTransportTcpKexConfigure(XL6SshTransportTcp* self, const void* client, size_t clientSize,
    const void* server, size_t serverSize, const XL6SshKexSelection* selection, const xsshtransportkexrules* rules)
{
    xsshtransportcore* core = idleTcpCore(self);
    if (!core) return XSSH_ERROR_STATE;
    xsshkexinit left, right;
    xsshkexnegotiation chosen;
    int code = xl6SshTransportProposals(client, clientSize, NULL, server, serverSize, NULL, selection, &left, &right, &chosen);
    if (code != XSSH_OK) return code;
    const bool localClient = core->State.Role == XSSH_ROLE_CLIENT;
    return xrtSshTransportCoreKexConfigure(core, localClient ? &left : &right, localClient ? &right : &left, &chosen, rules);
}

int xl6SshTransportTcpSetReadAesGcm(XL6SshTransportTcp* self, xbytesview key, xbytesview iv, double timer)
{
    xsshtransportcore* core = idleTcpCore(self);
    return core ? xrtSshTransportCoreSetReadAesGcm(core, key, iv, timer) : XSSH_ERROR_STATE;
}

int xl6SshTransportTcpSetWriteAesGcm(XL6SshTransportTcp* self, xbytesview key, xbytesview iv, double timer)
{
    xsshtransportcore* core = idleTcpCore(self);
    return core ? xrtSshTransportCoreSetWriteAesGcm(core, key, iv, timer) : XSSH_ERROR_STATE;
}

size_t xl6SshTransportTcpInputSize(XL6SshTransportTcp* self)
{
    return self->ready ? xrtNetBufSize(&self->input) : 0;
}

size_t xl6SshTransportTcpInputLimit(XL6SshTransportTcp* self)
{
    return self->limit;
}

int xl6SshTransportTcpFeed(XL6SshTransportTcp* self, const void* input, size_t length, const XL6SshRange* range)
{
    if (!self->ready || self->value.ReadPending) return XSSH_ERROR_STATE;
    return xl6SshTcpAppend(&self->input, self->limit, input, length, range);
}

uint32 xl6SshTransportTcpReadPending(XL6SshTransportTcp* self)
{
    return self->value.ReadPending;
}

uint32 xl6SshTransportTcpWritePending(XL6SshTransportTcp* self)
{
    return self->value.WritePending;
}

int xl6SshTransportTcpIdentificationPrepare(XL6SshTransportTcp* self, xstrview banner)
{
    const xsshtransportstate* state = &self->value.Core.State;
    if (!self->ready || state->Phase != XSSH_TRANSPORT_IDENTIFICATION || state->LocalIdentification) return XSSH_ERROR_STATE;
    return xrtSshTransportTcpIdentificationPrepare(&self->value, banner);
}

int xl6SshTransportTcpIdentificationReadPrepare(XL6SshTransportTcp* self, XL6SshRange* banner)
{
    *banner = (XL6SshRange){0};
    const xsshtransportstate* state = &self->value.Core.State;
    if (!self->ready || state->Phase != XSSH_TRANSPORT_IDENTIFICATION || state->PeerIdentification) return XSSH_ERROR_STATE;
    xstrview view;
    int code = xrtSshTransportTcpIdentificationReadPrepare(&self->value, &self->input, &view);
    if (code != XSSH_OK) return code;
    xnetspan front;
    if (!xrtNetBufFront(&self->input, &front) || front.Size < self->value.ReadSize) {
        (void)xrtSshTransportTcpReadAbort(&self->value);
        return XSSH_ERROR_STATE;
    }
    *banner = xl6SshMessageRange(front.Data, view.Data, view.Size);
    return XSSH_OK;
}

int xl6SshTransportTcpWritePrepare(XL6SshTransportTcp* self, const void* input, size_t length,
    const XL6SshRange* range, double timer)
{
    xbytesview payload;
    if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT;
    return xrtSshTransportTcpWritePrepare(&self->value, payload, timer);
}

int xl6SshTransportTcpWritePrepareWithPadding(XL6SshTransportTcp* self, xbytesview payload,
    double timer, XL6SshPadProc callback, void* user)
{
    XL6SshPaddingSource source = {callback, user};
    return xrtSshTransportTcpWritePrepareWithPadding(&self->value, payload, xl6SshPaddingInvoke, &source, timer);
}

typedef struct XL6SshTcpSubmit {
    xsshtransporttcp* transport;
    double timer;
    xnetresult result;
    xsshrekeydecision decision;
} XL6SshTcpSubmit;

static bool submitTransport(struct xnetstream* stream, void* data)
{
    XL6SshTcpSubmit* call = data;
    call->result = xrtSshTransportTcpWriteSubmit(call->transport, stream, call->timer, &call->decision);
    return true;
}

int xl6SshTransportTcpWriteSubmit(XL6SshTransportTcp* self, xvalue* transport, double timer, uint32* decision)
{
    *decision = XSSH_REKEY_NONE;
    /* Reject invalid timers before a successful send can consume Output. */
    if (!self->ready || !self->value.WritePending || !(timer >= 0.0 && timer <= DBL_MAX)) return XNET_RESULT_ERROR;
    /* A local write can still be queued when the peer transaction fails. */
    if (self->value.Core.State.Phase == XSSH_TRANSPORT_CLOSED) return XNET_RESULT_ERROR;
    const xvalue* owner = xrtValueObjectGet(transport, XRT_STR_LITERAL("handle"));
    XL6SshTcpSubmit call = {&self->value, timer, XNET_RESULT_ERROR, XSSH_REKEY_NONE};
    if (!xl6ForeignTcpVisitV1(owner, submitTransport, &call)) return XNET_RESULT_ERROR;
    *decision = call.decision;
    return call.result;
}

int xl6SshTransportTcpWriteAbort(XL6SshTransportTcp* self)
{
    return xrtSshTransportTcpWriteAbort(&self->value);
}

size_t xl6SshTransportTcpWriteSize(XL6SshTransportTcp* self)
{
    return xrtSshTransportTcpWriteSize(&self->value);
}

int xl6SshTransportTcpReadInspect(XL6SshTransportTcp* self, xsshpacketneed* need)
{
    *need = (xsshpacketneed){0};
    return xrtSshTransportTcpReadInspect(&self->value, &self->input, need);
}

int xl6SshTransportTcpReadPrepare(XL6SshTransportTcp* self, void* plain, size_t capacity,
    double timer, XL6SshPacketView* packet, bool* decoded)
{
    *packet = (XL6SshPacketView){0};
    *decoded = false;
    const bool workspace = self->value.Core.Codec.ReadMode != XSSH_PACKET_MODE_PLAIN;
    xsshpacketview value;
    bool clean = !xrtGetError();
    int code = xrtSshTransportTcpReadPrepare(&self->value, &self->input, &value, plain, capacity, timer);
    xl6SshReadStatus(code, clean);
    if (code != XSSH_OK) return code;
    if (workspace) {
        *packet = xl6SshOffsets(&value, plain);
        *decoded = true;
    } else {
        xnetspan front;
        if (!xrtNetBufFront(&self->input, &front) || front.Size < self->value.ReadSize) {
            (void)xrtSshTransportTcpReadAbort(&self->value);
            return XSSH_ERROR_STATE;
        }
        *packet = xl6SshOffsets(&value, front.Data);
    }
    return XSSH_OK;
}

int xl6SshTransportTcpCopyInput(XL6SshTransportTcp* self, void* data, size_t capacity,
    const XL6SshRange* range, size_t* required)
{
    *required = 0;
    if (!self->ready || !self->value.ReadPending) return XSSH_ERROR_STATE;
    if (self->value.ReadPending == XSSH_TRANSPORT_TCP_PENDING_PACKET &&
        self->value.Core.Codec.ReadMode != XSSH_PACKET_MODE_PLAIN) return XSSH_ERROR_STATE;
    size_t count = self->value.ReadSize;
    if (range->Offset > count || range->Size > count - range->Offset) return XSSH_ERROR_ARGUMENT;
    *required = range->Size;
    if (range->Size > capacity) return XSSH_ERROR_SPACE;
    if (!range->Size) return XSSH_OK;
    return xrtNetBufPeek(&self->input, range->Offset, data, range->Size) == range->Size ? XSSH_OK : XSSH_ERROR_STATE;
}

int xl6SshTransportTcpReadCommit(XL6SshTransportTcp* self, double timer, uint32* decision)
{
    xsshrekeydecision next = XSSH_REKEY_NONE;
    int code = xrtSshTransportTcpReadCommit(&self->value, timer, &next);
    *decision = next;
    return code;
}

int xl6SshTransportTcpReadAbort(XL6SshTransportTcp* self)
{
    return xrtSshTransportTcpReadAbort(&self->value);
}

static bool destroyTransportTcp(void* raw)
{
    xl6SshTransportTcpDrop(raw);
    return true;
}

static bool beginTransportTcp(void* raw, void* scope)
{
    XL6SshTransportTcp* core = raw;
    if (core->active) {
        xrtSetErrorKind(XERR_STATE);
        return false;
    }
    core->active = true;
    *(XL6SshTransportTcp**)scope = core;
    return true;
}

static bool endTransportTcp(void* scope)
{
    (*(XL6SshTransportTcp**)scope)->active = false;
    return true;
}

static bool busyTransportTcp(const void* raw)
{
    return ((const XL6SshTransportTcp*)raw)->active;
}

/* Padding callbacks run synchronously. A nested call must never advance
 * sequence numbers or release the core being used by the outer call. */
const XL6_ForeignViewDescriptorV1 xl6SshTransportTcpPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xssh.transport.tcp", .watchAlignment = 1,
    .callBytes = sizeof(XL6SshTransportTcpScope), .callAlignment = _Alignof(XL6SshTransportTcpScope),
    .CallBegin = beginTransportTcp, .CallEnd = endTransportTcp, .Busy = busyTransportTcp,
    .Destroy = destroyTransportTcp, .DestroyUnadopted = destroyTransportTcp,
    .flags = XL6_FOREIGN_VIEW_DEFER_ACTIVE_DESTROY | XL6_FOREIGN_VIEW_DESTROY_OWNS_NATIVE_SCOPE
};
