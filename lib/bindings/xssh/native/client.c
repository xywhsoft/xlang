#include "xlang_xssh_client.h"
#include <__xl_runtime/xl6_callback_failure.h>
#include <__xl_runtime/xl_foreign_error.h>

enum {
    CLIENT_OPEN = 1, CLIENT_READY, CLIENT_HOST_KEY, CLIENT_AUTHENTICATE, CLIENT_PACKET,
    CLIENT_DATA, CLIENT_REKEY, CLIENT_ERROR, CLIENT_END, CLIENT_HIGH_WATER, CLIENT_LOW_WATER,
    CLIENT_DRAIN, CLIENT_CLOSE, CLIENT_CHANNEL, CLIENT_GLOBAL, CLIENT_WAKE
};

static xsshsessionstreamdecision clientNotify(XL6SshClientEvent event)
{
    XL6SshClient* self = event.client;
    if (self->link.failed) return XSSH_SESSION_STREAM_ABORT;
    xl6_error_scope scope = {0};
    xl6_error_result result;
    if (xl6ErrorScopeBegin(&scope)) {
        self->handler(&event, self->link.data);
        result = xl6ErrorScopeEnd(&scope);
    } else {
        result = (xl6_error_result){false, xrtTakeError()};
    }
    if (!result.ok) {
        self->link.failed = true;
        if (event.kind != CLIENT_PACKET && event.kind != CLIENT_CLOSE)
            (void)xrtSshClientAbort(&self->value);
        xl6CallbackFailureRecordV1(result);
        return XSSH_SESSION_STREAM_ABORT;
    }
    return event.decision;
}

static void clientOpen(xsshclient* client, void* raw)
{
    (void)client;
    clientNotify((XL6SshClientEvent){.client = raw, .kind = CLIENT_OPEN});
}

static void clientReady(xsshclient* client, void* raw)
{
    (void)client;
    clientNotify((XL6SshClientEvent){.client = raw, .kind = CLIENT_READY});
}

static void clientHostKey(xsshclient* client, void* raw)
{
    (void)client;
    clientNotify((XL6SshClientEvent){.client = raw, .kind = CLIENT_HOST_KEY});
}

static void clientAuthenticate(xsshclient* client, void* raw)
{
    (void)client;
    clientNotify((XL6SshClientEvent){.client = raw, .kind = CLIENT_AUTHENTICATE});
}

static xsshsessionstreamdecision clientPacket(xsshclient* client, const xsshsessiontcppacket* packet, void* raw)
{
    (void)client;
    return clientNotify((XL6SshClientEvent){.client = raw, .kind = CLIENT_PACKET,
        .packet = packet, .value = (int)packet->Session.Kind, .decision = XSSH_SESSION_STREAM_ACCEPT});
}

static void clientData(xsshclient* client, xsshchannel* channel, xsshchanneliostream stream, void* raw)
{
    (void)client;
    clientNotify((XL6SshClientEvent){.client = raw, .kind = CLIENT_DATA,
        .channel = channel, .value = (int)stream});
}

static void clientRekey(xsshclient* client, xsshrekeydecision decision, void* raw)
{
    (void)client;
    clientNotify((XL6SshClientEvent){.client = raw, .kind = CLIENT_REKEY,
        .value = (int)decision});
}

static void clientError(xsshclient* client, xsshcode code, const xerror* error, void* raw)
{
    (void)client;
    (void)error;
    clientNotify((XL6SshClientEvent){.client = raw, .kind = CLIENT_ERROR,
        .value = (int)code});
}

static void clientEnd(xsshclient* client, void* raw)
{
    (void)client;
    clientNotify((XL6SshClientEvent){.client = raw, .kind = CLIENT_END});
}

static void clientHigh(xsshclient* client, size_t queued, void* raw)
{
    (void)client;
    clientNotify((XL6SshClientEvent){.client = raw, .kind = CLIENT_HIGH_WATER,
        .queued = queued});
}

static void clientLow(xsshclient* client, size_t queued, void* raw)
{
    (void)client;
    clientNotify((XL6SshClientEvent){.client = raw, .kind = CLIENT_LOW_WATER,
        .queued = queued});
}

static void clientDrain(xsshclient* client, void* raw)
{
    (void)client;
    clientNotify((XL6SshClientEvent){.client = raw, .kind = CLIENT_DRAIN});
}

static void clientClose(xsshclient* client, xnetresult result, const xerror* error, void* raw)
{
    (void)client;
    (void)error;
    clientNotify((XL6SshClientEvent){.client = raw, .kind = CLIENT_CLOSE,
        .value = (int)result});
}

static void clientChannel(xsshclient* client, const xsshclientchannelnotice* notice, void* raw)
{
    (void)client;
    clientNotify((XL6SshClientEvent){.client = raw, .kind = CLIENT_CHANNEL,
        .notice = notice, .channel = notice->Channel, .value = (int)notice->Event});
}

static void clientGlobal(xsshclient* client, const xsshclientglobalnotice* notice, void* raw)
{
    (void)client;
    clientNotify((XL6SshClientEvent){.client = raw, .kind = CLIENT_GLOBAL,
        .global = notice, .value = (int)notice->Event});
}

static const xsshclientevents clientEvents = {
    clientOpen, clientReady, clientHostKey, clientAuthenticate, clientPacket, clientData, clientRekey,
    clientError, clientEnd, clientHigh, clientLow, clientDrain, clientClose, clientChannel, clientGlobal
};

static xsshclienthostdecision deferHost(xsshclientcore* core, const xsshclienthost* host, void* data)
{
    (void)core;
    (void)host;
    (void)data;
    return XSSH_CLIENT_HOST_DEFER;
}

void xl6SshClientConfigInit(bool* ok, XL6SshClientConfig* output)
{
    xsshclientconfig config;
    *output = (XL6SshClientConfig){0};
    *ok = xrtSshClientConfigInit(&config);
    if (!*ok) return;
    output->Core.AuthGuard = config.Core.AuthGuard;
    output->Core.OutputInitial = config.Core.OutputInitial;
    output->Core.OutputLimit = config.Core.OutputLimit;
    output->Core.ProbeNone = config.Core.ProbeNone;
    output->Channels = config.Channels;
    output->ReadyTimeout = config.ReadyTimeout;
    output->ControlInitial = config.ControlInitial;
    output->ControlLimit = config.ControlLimit;
    output->GlobalReplyLimit = config.GlobalReplyLimit;
}

int xl6SshClientConnect(xvalue* engine, const XL6SshClientConfig* config, xstrview user, xstrview address, uint16 port,
    XL6SshClientHandler handler, void* data, const XL6SshStreamOwner* owner, uint64 affinity, xstrview version,
    XL6SshClient** output)
{
    *output = NULL;
    xnetaddr target;
    xsshclientconfig options;
    if (!port || !handler || !owner || !config || !user.Size || !version.Size ||
        version.Size > XSSH_IDENTIFICATION_MAX || user.Size > SIZE_MAX - sizeof(XL6SshClient) - version.Size ||
        config->ReadyTimeout < 0 || !config->Core.OutputInitial || config->Core.OutputInitial > config->Core.OutputLimit ||
        !xrtNetAddrTryParse(&target, address, port) || !xrtSshClientConfigInit(&options)) {
        xrtSetErrorKind(XERR_ARGUMENT);
        return -1;
    }
    XL6SshStream* link = xl6SshStreamAllocate(sizeof(XL6SshClient) + user.Size + version.Size, data, owner, affinity);
    if (!link) return -1;
    XL6SshClient* self = (XL6SshClient*)link;
    char* storage = (char*)(self + 1);
    memcpy(storage, user.Data, user.Size);
    memcpy(storage + user.Size, version.Data, version.Size);
    options.Core.User = (xstrview){storage, user.Size};
    options.Core.Version = (xstrview){storage + user.Size, version.Size};
    options.Core.AuthGuard = config->Core.AuthGuard;
    options.Core.OutputInitial = config->Core.OutputInitial;
    options.Core.OutputLimit = config->Core.OutputLimit;
    options.Core.ProbeNone = config->Core.ProbeNone;
    options.Core.HostKey = deferHost;
    options.Channels = config->Channels;
    options.ReadyTimeout = config->ReadyTimeout;
    options.ControlInitial = config->ControlInitial;
    options.ControlLimit = config->ControlLimit;
    options.GlobalReplyLimit = config->GlobalReplyLimit;
    self->handler = handler;
    if (!xrtSshClientInit(&self->value, &options, &clientEvents, self)) {
        xl6SshStreamDrop(link);
        xrtSetErrorKind(XERR_ARGUMENT);
        return -1;
    }
    link->client = true;
    link->session = xrtSshClientStream(&self->value);
    link->dispatch = xrtSshClientNetEvents();
    link->dispatchData = xrtSshClientNetData(&self->value);
    if (xl6SshStreamSubmit(link, engine, target, false) != 0) return -1;
    *output = self;
    return 0;
}

/* Clear Worker buffers immediately after native Close. A failed Connect
 * never reaches Close and is cleared by the last shell credit instead. */
void xl6SshClientRelease(XL6SshClient* self)
{
    if (self->link.session && xrtSshClientClear(&self->value)) self->link.session = NULL;
}

void xl6SshClientWakeNotify(XL6SshClient* self)
{
    if (xrtSshClientIsCurrent(&self->value))
        clientNotify((XL6SshClientEvent){.client = self, .kind = CLIENT_WAKE});
}

void xl6SshClientDrop(XL6SshClient* self)
{
    if (self) xl6SshStreamDrop(&self->link);
}

bool xl6SshClientStop(XL6SshClient* self)
{
    return xl6SshStreamStop(&self->link);
}

bool xl6SshClientWake(XL6SshClient* self)
{
    return xl6SshStreamWake(&self->link);
}

int xl6SshClientWait(XL6SshClient* self, int64 timeout)
{
    return xl6SshStreamWait(&self->link, timeout);
}

bool xl6SshClientFinished(XL6SshClient* self)
{
    return xl6SshStreamFinished(&self->link);
}

uint32 xl6SshClientKind(XL6SshClientEvent* event)
{
    return event->kind;
}

int xl6SshClientValue(XL6SshClientEvent* event)
{
    return event->value;
}

size_t xl6SshClientQueued(XL6SshClientEvent* event)
{
    return event->queued;
}

uint32 xl6SshClientState(XL6SshClientEvent* event)
{
    return xrtSshClientState(&event->client->value);
}

bool xl6SshClientIsCurrent(XL6SshClientEvent* event)
{
    return xrtSshClientIsCurrent(&event->client->value);
}

uint32 xl6SshClientStream(XL6SshClientEvent* event)
{
    return xrtSshSessionStreamState(xrtSshClientStream(&event->client->value));
}

uint32 xl6SshClientSession(XL6SshClientEvent* event)
{
    xsshsessiontcp* session = xrtSshClientSession(&event->client->value);
    return session ? xrtSshSessionTcpPhase(session) : XSSH_SESSION_FAILED;
}

uint32 xl6SshClientReader(XL6SshClientEvent* event)
{
    xsshsessionreader* reader = xrtSshClientReader(&event->client->value);
    return reader ? xrtSshSessionReaderState(reader) : XSSH_SESSION_READER_INVALID;
}

size_t xl6SshClientChannels(XL6SshClientEvent* event)
{
    xsshchannels* channels = xrtSshClientChannels(&event->client->value);
    return channels ? xrtSshChannelsCount(channels) : 0;
}

size_t xl6SshClientGlobalReplies(XL6SshClientEvent* event)
{
    return xrtSshReplyQueueCount(xrtSshClientGlobalReplies(&event->client->value));
}

int xl6SshClientGlobalReplyReserve(XL6SshClientEvent* event, size_t capacity)
{
    if (event->kind == CLIENT_PACKET || event->kind == CLIENT_CLOSE) return XSSH_ERROR_STATE;
    if (capacity > event->client->value.Config.GlobalReplyLimit) return XSSH_ERROR_SPACE;
    return xrtSshClientGlobalReplyReserve(&event->client->value, capacity);
}

int xl6SshClientHostKey(XL6SshClientEvent* event, void* output, size_t capacity, size_t* size)
{
    *size = 0;
    xsshsessionreader* reader = xrtSshClientReader(&event->client->value);
    if (!reader || !event->client->value.HostNotified) return XSSH_ERROR_STATE;
    xbytesview view = xrtSshSessionReaderHostKey(reader);
    *size = view.Size;
    if (view.Size > capacity) return XSSH_ERROR_SPACE;
    if (view.Size) memcpy(output, view.Data, view.Size);
    return XSSH_OK;
}

int xl6SshClientHostKeyAccept(XL6SshClientEvent* event)
{
    if (!event->client->value.HostNotified || (event->kind != CLIENT_HOST_KEY && event->kind != CLIENT_WAKE))
        return XSSH_ERROR_STATE;
    return xrtSshClientHostKeyAccept(&event->client->value);
}

int xl6SshClientHostKeyReject(XL6SshClientEvent* event)
{
    if (!event->client->value.HostNotified || (event->kind != CLIENT_HOST_KEY && event->kind != CLIENT_WAKE))
        return XSSH_ERROR_STATE;
    return xrtSshClientHostKeyReject(&event->client->value);
}

int xl6SshClientMethods(XL6SshClientEvent* event, void* output, size_t capacity, size_t* size, bool* partial)
{
    xstrview methods = xrtSshClientCoreAuthMethods(&event->client->value.Core, partial);
    *size = methods.Size;
    if (methods.Size > capacity) return XSSH_ERROR_SPACE;
    if (methods.Size) memcpy(output, methods.Data, methods.Size);
    return XSSH_OK;
}

typedef struct XL6SshAttempt {
    xsshclientauthproc build;
    void* input;
} XL6SshAttempt;

/* The core may resize and retry one request. Disarm the provider before
 * a successful request can cause a nested authentication notification. */
static xsshcode buildAttempt(xsshclientcore* core, xsshwriter* output, const xsshclientauth* auth, void* raw)
{
    XL6SshAttempt* attempt = raw;
    xsshcode code = attempt->build(core, output, auth, attempt->input);
    if (code != XSSH_ERROR_SPACE) {
        core->Config.Authenticate = NULL;
        core->Config.AuthenticateData = NULL;
    }
    return code;
}

static int authenticate(XL6SshClientEvent* event, xsshclientauthproc build, void* input)
{
    XL6SshClient* self = event->client;
    if (self->authenticating || (!self->value.AuthNotified && !self->retryAuth) ||
        (event->kind != CLIENT_AUTHENTICATE && event->kind != CLIENT_WAKE)) return XSSH_ERROR_STATE;
    xsshclientcore* core = &self->value.Core;
    XL6SshAttempt attempt = {build, input};
    self->authenticating = true;
    core->Config.Authenticate = buildAttempt;
    core->Config.AuthenticateData = &attempt;
    int code = xrtSshClientContinue(&self->value);
    core->Config.Authenticate = NULL;
    core->Config.AuthenticateData = NULL;
    if (core->Output) xrtSecureZero(core->Output, core->OutputCapacity);
    self->authenticating = false;
    self->retryAuth = code != XSSH_OK && xrtSshClientState(&self->value) == XSSH_CLIENT_HANDSHAKE &&
        xrtSshSessionTcpAction(&self->value.Stream.Session) == XSSH_SESSION_ACTION_WRITE_AUTH_REQUEST;
    return code;
}

int xl6SshClientPassword(XL6SshClientEvent* event, const void* data, size_t size)
{
    xstrview password = {data, size};
    return authenticate(event, xrtSshClientPasswordAuth, &password);
}

int xl6SshClientIdentity(XL6SshClientEvent* event, const void* input, size_t length, const XL6SshEd25519IdentityView* view)
{
    xsshed25519identity identity;
    if (!xl6SshIdentityFields(input, length, view, &identity)) return XSSH_ERROR_ARGUMENT;
    return authenticate(event, xrtSshClientEd25519Auth, &identity);
}

int xl6SshClientPacket(XL6SshClientEvent* event, void* output, size_t capacity, uint32* kind, size_t* size)
{
    const xsshsessiontcppacket* packet = event->packet ? event->packet :
        xrtSshSessionStreamPacket(xrtSshClientStream(&event->client->value));
    *kind = XSSH_SESSION_PACKET_NONE;
    *size = 0;
    if (!packet) return XSSH_ERROR_STATE;
    *kind = packet->Session.Kind;
    *size = packet->Session.Payload.Size;
    if (*size > capacity) return XSSH_ERROR_SPACE;
    if (*size) memcpy(output, packet->Session.Payload.Data, *size);
    return XSSH_OK;
}

bool xl6SshClientDecide(XL6SshClientEvent* event, uint32 decision)
{
    if (event->kind != CLIENT_PACKET || decision > XSSH_SESSION_STREAM_ABORT) return false;
    event->decision = (xsshsessionstreamdecision)decision;
    return true;
}

int xl6SshClientPacketAccept(XL6SshClientEvent* event)
{
    if (event->kind != CLIENT_WAKE) return XSSH_ERROR_STATE;
    return xrtSshClientPacketAccept(&event->client->value);
}

int xl6SshClientPacketReject(XL6SshClientEvent* event)
{
    if (event->kind != CLIENT_WAKE) return XSSH_ERROR_STATE;
    return xrtSshClientPacketReject(&event->client->value);
}

int xl6SshClientPacketRetry(XL6SshClientEvent* event)
{
    if (event->kind != CLIENT_WAKE) return XSSH_ERROR_STATE;
    return xrtSshClientPacketRetry(&event->client->value);
}

bool xl6SshClientAbort(XL6SshClientEvent* event)
{
    if (event->kind == CLIENT_PACKET || event->kind == CLIENT_CLOSE) return false;
    return xrtSshClientAbort(&event->client->value);
}