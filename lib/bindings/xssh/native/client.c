#include "xlang_xssh_client.h"
#include <__xl_runtime/xl6_callback_failure.h>
#include <__xl_runtime/xl_foreign_error.h>
#include <__xl_runtime/xl6_native_handle.h>
#include <__xl_runtime/xl6_execution_resource.h>
#include <xl_foreign_net.h>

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
        .notice = {.HasChannel = true, .Local = channel->Core.Local}, .value = (int)stream});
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
        .notice = {.Local = notice->Channel ? notice->Channel->Core.Local : 0,
                   .Reason = notice->Reason, .ReplyToken = notice->ReplyToken, .Incoming = notice->Incoming,
                   .HasChannel = notice->Channel != NULL, .HasReplyToken = notice->HasReplyToken},
        .value = (int)notice->Event});
}

static void clientGlobal(xsshclient* client, const xsshclientglobalnotice* notice, void* raw)
{
    (void)client;
    clientNotify((XL6SshClientEvent){.client = raw, .kind = CLIENT_GLOBAL,
        .notice = {.HasReplyToken = true, .ReplyToken = notice->ReplyToken}, .value = (int)notice->Event});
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

/* The upstream Dial publishes the SSH Open callback before Dial completion.
 * Keep the factory's shell credit through completion. Only the worker can
 * replace borrowed events with a managed registration on the winning peer. */
typedef struct XL6SshDial {
    XL6SshClient* self;
    xnetresolver* resolver;
    const xnetdialconfig* options;
    const char* host;
    uint16 port;
    xnetdial* operation;
    xevent ready;
    xatomic32 completed;
    xnetstream* peer;
    xerror* failure;
    bool managed;
} XL6SshDial;

static void dialDone(xnetdial* dial, xnetresult result, xnetstream* peer, const xerror* error, void* raw)
{
    XL6SshDial* call = raw;
    (void)dial;
    call->peer = peer;
    if (result == XNET_RESULT_OK && peer) {
        call->managed = xl6SshStreamAdoptDial(&call->self->link, peer);
        if (!call->managed) {
            call->failure = xrtTakeError();
            (void)xrtNetStreamAbort(peer);
        }
    } else if (error) {
        call->failure = xrtErrorRef(error);
    }
    (void)xrtEventSet(&call->ready);
    xrtAtomic32Store(&call->completed, 1, XMEMORY_RELEASE);
}

static bool submitDial(xnetengine* engine, const struct xtlsclientconfig* tls, void* raw)
{
    XL6SshDial* call = raw;
    (void)tls;
    if (xrtNetEngineCurrent(engine)) {
        xrtSetErrorKind(XERR_STATE);
        return false;
    }
    if (!xrtNetEnginePin(engine)) return false;
    call->self->link.engine = engine;
    call->operation = xrtSshClientDial(&call->self->value, engine, call->resolver, call->host, call->port,
        call->options, dialDone, call);
    return call->operation != NULL;
}

static bool visitResolver(xvalue* engine, xvalue* resolver, XL6SshDial* call)
{
    const xstrview handle = XRT_STR_LITERAL("handle");
    XL6_NativeHandleAccessV1 access = {0};
    if (!xl6NativeHandleAccessBeginV1(xrtValueObjectGet(resolver, handle), xl6NetResolverHandlePolicyV1Get(),
            XL6_NATIVE_HANDLE_ACCESS_CALL_V1, &access)) return false;
    XL6_ExecutionScopeV1 scope = {0};
    bool entered = xl6ExecutionResourceEnterV1(access.raw, true, &scope);
    bool ok = false;
    if (entered) {
        call->resolver = scope.resolver;
        ok = xl6ForeignNetClientVisitV1(xrtValueObjectGet(engine, handle), NULL, submitDial, call);
        call->resolver = NULL;
    }
    xerror* error = ok ? NULL : xrtTakeError();
    if (entered) xl6ExecutionResourceLeaveV1(&scope);
    if (!xl6NativeHandleAccessEndV1(&access)) ok = false;
    if (error) xrtSetErrorTake(error);
    return ok;
}

static void cancelDial(void* raw)
{
    (void)xrtNetDialCancel(raw);
}

static bool dialClient(XL6SshClient* self, xvalue* engine, xvalue* resolver, const xnetdialconfig* options,
                       xstrview host, uint16 port, xcancel* cancel)
{
    if (!host.Size || host.Size == SIZE_MAX || memchr(host.Data, 0, host.Size)) {
        xrtSetErrorKind(XERR_ARGUMENT);
        return false;
    }
    char* name = xrtMalloc(host.Size + 1);
    if (!name) return false;
    memcpy(name, host.Data, host.Size);
    name[host.Size] = 0;
    XL6SshDial call = {.self = self, .options = options, .host = name, .port = port};
    xrtAtomic32Init(&call.completed, 0);
    if (!xrtEventInit(&call.ready, true, false)) {
        xrtFree(name);
        return false;
    }
    bool ok = visitResolver(engine, resolver, &call);
    xrtFree(name);
    if (call.operation) {
        xcancelwatch* watch = NULL;
        if (ok && cancel) {
            watch = xrtCancelWatch(cancel, cancelDial, call.operation);
            if (!watch) ok = false;
        }
        if (!ok) (void)xrtNetDialCancel(call.operation);
        if (xrtEventWait(&call.ready) != XWAIT_OK) {
            ok = false;
            (void)xrtNetDialCancel(call.operation);
        }
        /* Wait out the physical Set call before disposing the stack event. */
        while (!xrtAtomic32Load(&call.completed, XMEMORY_ACQUIRE)) xrtThreadYield();
        /* Unwatch joins an in-flight cancellation before the last caller credit drops. */
        if (watch && !xrtCancelUnwatchChecked(watch)) abort();
        xrtNetDialDestroy(call.operation);
        self->link.peer = call.peer;
        if (call.peer && !call.managed) {
            /* Failure to register an owner leaves the native callbacks
             * borrowing self until Close and its reader cleanup return. */
            (void)xrtNetStreamAbort(call.peer);
            if (xrtNetStreamWaitRetired(call.peer, XRT_WAIT_FOREVER) != XWAIT_OK)
                while (xrtNetStreamPollRetired(call.peer) != XWAIT_OK) xrtThreadYield();
        }
    }
    (void)xrtEventUnit(&call.ready);
    if (call.failure) xrtSetErrorTake(call.failure);
    if (ok && call.managed) return true;
    if (!xrtGetError()) xrtSetErrorKind(XERR_STATE);
    return false;
}

void xl6SshClientDialConfigInit(xnetdialconfig* output)
{
    xrtNetDialConfigInit(output);
}

bool xl6SshClientDialConfigValid(const xnetdialconfig* options)
{
    xerror* saved = xrtTakeError();
    bool valid = xrtNetDialConfigValid(options);
    xrtSetErrorTake(saved);
    return valid;
}

static int startClient(bool listen, xvalue* resolver, const xnetdialconfig* dial, xcancel* cancel,
    xvalue* engine, const XL6SshClientConfig* config, xstrview user, xstrview address, uint16 port,
    XL6SshClientHandler handler, void* data, const XL6SshStreamOwner* owner, uint64 affinity, xstrview version,
    XL6SshClient** output)
{
    *output = NULL;
    xnetaddr target;
    xsshclientconfig options;
    if ((!listen && !port) || !handler || !owner || !config || !user.Size || !version.Size ||
        version.Size > XSSH_IDENTIFICATION_MAX || user.Size > SIZE_MAX - sizeof(XL6SshClient) - version.Size ||
        config->ReadyTimeout < 0 || !config->Core.OutputInitial || config->Core.OutputInitial > config->Core.OutputLimit ||
        (!dial && !xrtNetAddrTryParse(&target, address, port)) || !xrtSshClientConfigInit(&options)) {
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
    if (dial) {
        if (!dialClient(self, engine, resolver, dial, address, port, cancel)) {
            xl6SshStreamDrop(link);
            return -1;
        }
    } else if (xl6SshStreamSubmit(link, engine, target, listen) != 0) return -1;
    *output = self;
    return 0;
}

int xl6SshClientDial(xvalue* engine, xvalue* resolver, const XL6SshClientConfig* config, const xnetdialconfig* options,
    xstrview user, xstrview host, uint16 port, XL6SshClientHandler handler, void* data,
    const XL6SshStreamOwner* owner, xstrview version, XL6SshClient** output)
{
    *output = NULL;
    if (!options || !resolver || !xrtNetDialConfigValid(options)) return -1;
    return startClient(false, resolver, options, NULL, engine, config, user, host, port, handler, data, owner,
        options->Affinity, version, output);
}

int xl6SshClientDialCancel(xvalue* engine, xvalue* resolver, const XL6SshClientConfig* config, const xnetdialconfig* options,
    xstrview user, xstrview host, uint16 port, XL6SshClientHandler handler, void* data,
    const XL6SshStreamOwner* owner, xvalue* token, xstrview version, XL6SshClient** output)
{
    *output = NULL;
    if (!options || !resolver || !xrtNetDialConfigValid(options)) return -1;
    XL6_NativeHandleAccessV1 access = {0};
    if (!xl6NativeHandleAccessBeginV1(xrtValueObjectGet(token, XRT_STR_LITERAL("handle")),
            xl6CancellationTokenHandlePolicyV1Get(), XL6_NATIVE_HANDLE_ACCESS_CALL_V1, &access)) return -1;
    int status = -1;
    if (xrtCancelRequested(access.raw)) {
        xrtSetErrorKind(XERR_CANCELLED);
    } else {
        status = startClient(false, resolver, options, access.raw, engine, config, user, host, port, handler, data,
            owner, options->Affinity, version, output);
    }
    xerror* saved = status ? xrtTakeError() : NULL;
    if (!xl6NativeHandleAccessEndV1(&access)) {
        xl6SshClientDrop(*output);
        *output = NULL;
        status = -1;
    }
    if (saved) xrtSetErrorTake(saved);
    return status;
}

int xl6SshClientConnect(xvalue* engine, const XL6SshClientConfig* config, xstrview user, xstrview address, uint16 port,
    XL6SshClientHandler handler, void* data, const XL6SshStreamOwner* owner, uint64 affinity, xstrview version,
    XL6SshClient** output)
{
    return startClient(false, NULL, NULL, NULL, engine, config, user, address, port, handler, data, owner, affinity, version, output);
}

int xl6SshClientListenOnce(xvalue* engine, const XL6SshClientConfig* config, xstrview user, xstrview address, uint16 port,
    XL6SshClientHandler handler, void* data, const XL6SshStreamOwner* owner, uint64 affinity, xstrview version,
    XL6SshClient** output)
{
    return startClient(true, NULL, NULL, NULL, engine, config, user, address, port, handler, data, owner, affinity, version, output);
}

bool xl6SshClientAttach(XL6SshClient* self, xnetstream* peer)
{
    return xrtSshClientAttach(&self->value, peer);
}

uint16 xl6SshClientPort(XL6SshClient* self)
{
    return xl6SshStreamPort(&self->link);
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
    if (event->client->building || event->kind == CLIENT_PACKET || event->kind == CLIENT_CLOSE) return XSSH_ERROR_STATE;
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
    if (event->client->building || event->kind != CLIENT_WAKE) return XSSH_ERROR_STATE;
    return xrtSshClientPacketAccept(&event->client->value);
}

int xl6SshClientPacketReject(XL6SshClientEvent* event)
{
    if (event->client->building || event->kind != CLIENT_WAKE) return XSSH_ERROR_STATE;
    return xrtSshClientPacketReject(&event->client->value);
}

int xl6SshClientPacketRetry(XL6SshClientEvent* event)
{
    if (event->client->building || event->kind != CLIENT_WAKE) return XSSH_ERROR_STATE;
    return xrtSshClientPacketRetry(&event->client->value);
}

bool xl6SshClientAbort(XL6SshClientEvent* event)
{
    if (event->client->building || event->kind == CLIENT_PACKET || event->kind == CLIENT_CLOSE) return false;
    return xrtSshClientAbort(&event->client->value);
}

/* Copy notice fields before user code can advance the driver. Channel
 * numbers are always resolved against the client on its owning worker. */
void xl6SshClientNotice(XL6SshClientEvent* event, XL6SshClientNotice* result)
{
    *result = event->notice;
}

static bool clientWritable(XL6SshClientEvent* event)
{
    return !event->client->building && xrtSshClientState(&event->client->value) == XSSH_CLIENT_READY &&
        (event->kind == CLIENT_READY || event->kind == CLIENT_WAKE || event->kind == CLIENT_CHANNEL ||
         event->kind == CLIENT_GLOBAL || event->kind == CLIENT_DATA || event->kind == CLIENT_DRAIN ||
         event->kind == CLIENT_LOW_WATER);
}

static xsshchannel* clientChannelAt(XL6SshClientEvent* event, uint32 local)
{
    xsshclient* client = &event->client->value;
    xsshchannels* channels = xrtSshClientChannels(client);
    xsshchannel* channel = channels ? xrtSshChannelsGet(channels, local) : NULL;
    return channel && xrtSshClientOwnsChannel(client, channel) ? channel : NULL;
}

bool xl6SshClientOwnsChannel(XL6SshClientEvent* event, uint32 local)
{
    return clientChannelAt(event, local) != NULL;
}

void xl6SshClientLookup(XL6SshClientEvent* event, uint32 local, bool* found, XL6SshChannelInfo* snapshot)
{
    xsshchannel* channel = clientChannelAt(event, local);
    *snapshot = (XL6SshChannelInfo){0};
    *found = channel && xl6SshChannelInfo(channel, snapshot) == 0;
}

int xl6SshClientReserve(XL6SshClientEvent* event, uint32 local, size_t capacity)
{
    if (!clientWritable(event)) return XSSH_ERROR_STATE;
    xsshchannel* channel = clientChannelAt(event, local);
    return channel ? xrtSshChannelReplyReserve(channel, capacity) : XSSH_ERROR_ARGUMENT;
}

size_t xl6SshClientWriterSpace(XL6SshClientWriter* target)
{
    return xrtSshWriterRemaining(target->writer);
}

bool xl6SshClientWriterByte(XL6SshClientWriter* target, uint8 value)
{
    if (target->code == XSSH_OK) target->code = xrtSshWriteByte(target->writer, value);
    return target->code == XSSH_OK;
}

bool xl6SshClientWriterU32(XL6SshClientWriter* target, uint32 value)
{
    if (target->code == XSSH_OK) target->code = xrtSshWriteU32(target->writer, value);
    return target->code == XSSH_OK;
}

bool xl6SshClientWriterString(XL6SshClientWriter* target, xbytesview value)
{
    if (target->code == XSSH_OK) target->code = xrtSshWriteString(target->writer, value);
    return target->code == XSSH_OK;
}

bool xl6SshClientWriterBytes(XL6SshClientWriter* target, xbytesview value)
{
    if (target->code == XSSH_OK) target->code = xrtSshWriteBytes(target->writer, value);
    return target->code == XSSH_OK;
}

bool xl6SshClientWriterOpen(XL6SshClientWriter* target, xstrview type, xbytesview fields)
{
    const xsshchannelcore* channel = target->channel;
    if (target->code == XSSH_OK) {
        target->code = channel ? xrtSshChannelOpenWrite(target->writer, type, channel->Local,
            channel->Window.ReceiveWindow, channel->Window.ReceiveMaxPacket, fields) : XSSH_ERROR_STATE;
    }
    return target->code == XSSH_OK;
}

typedef struct XL6SshClientBuilder {
    XL6SshClient* client;
    XL6SshClientBuild write;
    void* data;
} XL6SshClientBuilder;

static xsshcode buildClientOpen(xsshwriter* writer, const xsshchannelcore* channel, void* raw)
{
    XL6SshClientBuilder* builder = raw;
    XL6SshClientWriter wrapper = {writer, channel, XSSH_OK};
    if (builder->client) builder->client->building = true;
    bool ok = builder->write(&wrapper, builder->data);
    if (builder->client) builder->client->building = false;
    if (wrapper.code != XSSH_OK) return wrapper.code;
    return ok ? XSSH_OK : XSSH_ERROR_CALLBACK;
}

static xsshcode buildClientMessage(xsshwriter* writer, void* raw)
{
    return buildClientOpen(writer, NULL, raw);
}

static int clientOutput(XL6SshClientEvent* event, xbytesview payload, XL6SshClientBuilder* builder,
    int64 local, bool channelReply, uint64 token)
{
    if (!clientWritable(event)) return XSSH_ERROR_STATE;
    if (local < -1 || local > UINT32_MAX) return XSSH_ERROR_ARGUMENT;
    xsshclient* client = &event->client->value;
    xsshchannel* channel = local < 0 ? NULL : clientChannelAt(event, (uint32)local);
    if (local >= 0 && !channel) return XSSH_ERROR_ARGUMENT;
    /* Session owns the global queue. Only channel requests supply an explicit one. */
    if (channelReply && !channel) return XSSH_ERROR_ARGUMENT;
    xsshreplyqueue* replies = channelReply ? &channel->Replies : NULL;
    if (builder) return xrtSshClientBuild(client, buildClientMessage, builder, channel, replies, token);
    int code = xrtSshClientSend(client, payload, channel, replies, token);
    /* The transport owns the bound packet. Do not retain a caller view
     * across backpressure, even if WriteCommit will only clear the view. */
    if (code == XSSH_OK && client->Stream.Session.Session.WriteBound)
        client->Stream.Session.Session.WritePayload = (xbytesview){0};
    return code;
}

int xl6SshClientSend(XL6SshClientEvent* event, xbytesview payload, int64 local, bool channelReply, uint64 token)
{
    return clientOutput(event, payload, NULL, local, channelReply, token);
}

int xl6SshClientBuild(XL6SshClientEvent* event, XL6SshClientBuild write, void* data, int64 local, bool channelReply, uint64 token)
{
    if (!write) return XSSH_ERROR_ARGUMENT;
    XL6SshClientBuilder builder = {event->client, write, data};
    return clientOutput(event, (xbytesview){0}, &builder, local, channelReply, token);
}

int xl6SshClientChannelOpen(XL6SshClientEvent* event, XL6SshClientBuild write, void* data, uint32* local)
{
    *local = 0;
    if (!clientWritable(event)) return XSSH_ERROR_STATE;
    if (!write) return XSSH_ERROR_ARGUMENT;
    XL6SshClientBuilder builder = {event->client, write, data};
    xsshchannel* channel = NULL;
    int code = xrtSshClientChannelOpen(&event->client->value, buildClientOpen, &builder, &channel);
    if (code == XSSH_OK) *local = channel->Core.Local;
    return code;
}

static const xsshchannelopen* clientIncoming(XL6SshClientEvent* event)
{
    if (event->client->building) return NULL;
    if (event->kind == CLIENT_PACKET) return event->client->value.OpenCurrent;
    if (event->kind != CLIENT_WAKE) return NULL;
    const xsshsessiontcppacket* packet = xrtSshSessionStreamPacket(xrtSshClientStream(&event->client->value));
    if (!packet || packet->Session.Kind != XSSH_SESSION_PACKET_CONNECTION ||
        packet->Session.Message.Connection.Kind != XSSH_CONNECTION_PACKET_CHANNEL_OPEN) return NULL;
    return &packet->Session.Message.Connection.Message.ChannelOpen;
}

int xl6SshClientChannelAccept(XL6SshClientEvent* event, uint32* local)
{
    *local = 0;
    const xsshchannelopen* incoming = clientIncoming(event);
    if (!incoming) return XSSH_ERROR_STATE;
    xsshchannel* channel = NULL;
    int code = xrtSshClientChannelAccept(&event->client->value, incoming, &channel);
    if (code == XSSH_OK) *local = channel->Core.Local;
    return code;
}

int xl6SshClientChannelReject(XL6SshClientEvent* event, uint32 reason)
{
    const xsshchannelopen* incoming = clientIncoming(event);
    return incoming ? xrtSshClientChannelReject(&event->client->value, incoming, reason) : XSSH_ERROR_STATE;
}

/* Try a builder against a bounded local window. A partial payload is
 * neither returned nor exposed across the synchronous callback. */
static int measureClient(const xsshchannelcore* channel, XL6SshClientBuild write, void* data, size_t limit, size_t* size)
{
    uint8 scratch[XSSH_CLIENT_CONTROL_INITIAL_DEFAULT];
    xsshwriter writer;
    *size = 0;
    if (!write || !limit || limit > sizeof(scratch) || !xrtSshWriterInit(&writer, scratch, limit))
        return XSSH_ERROR_ARGUMENT;
    XL6SshClientBuilder builder = {NULL, write, data};
    int code = buildClientOpen(&writer, channel, &builder);
    xrtSecureZero(scratch, limit);
    if (code == XSSH_OK) *size = writer.Size;
    return code;
}

int xl6SshClientMeasure(XL6SshClientBuild write, void* data, size_t limit, size_t* size)
{
    return measureClient(NULL, write, data, limit, size);
}

int xl6SshClientMeasureOpen(const xsshchannelcore* channel, XL6SshClientBuild write, void* data, size_t limit, size_t* size)
{
    *size = 0;
    if (!channel || xrtSshChannelCorePhase(channel) != XSSH_CHANNEL_CORE_OPENING) return XSSH_ERROR_STATE;
    xsshchannelcore snapshot = *channel;
    return measureClient(&snapshot, write, data, limit, size);
}

size_t xl6SshClientReadable(XL6SshClientEvent* event, uint32 local, uint32 stream)
{
    xsshchannel* channel = clientChannelAt(event, local);
    return channel ? xrtSshChannelIoReadable(&channel->Io, stream) : 0;
}

int xl6SshClientRead(XL6SshClientEvent* event, uint32 local, void* output, size_t capacity, uint32 stream, size_t* read)
{
    *read = 0;
    if (!clientWritable(event)) return XSSH_ERROR_STATE;
    xsshchannel* channel = clientChannelAt(event, local);
    return channel ? xrtSshChannelIoRead(&channel->Io, stream, output, capacity, read) : XSSH_ERROR_ARGUMENT;
}

int xl6SshClientWrite(XL6SshClientEvent* event, uint32 local, xbytesview payload, uint32 stream)
{
    if (!clientWritable(event)) return XSSH_ERROR_STATE;
    xsshchannel* channel = clientChannelAt(event, local);
    return channel ? xrtSshChannelIoWrite(&channel->Io, stream, payload.Data, payload.Size) : XSSH_ERROR_ARGUMENT;
}

size_t xl6SshClientPending(XL6SshClientEvent* event, uint32 local, uint32 stream)
{
    xsshchannel* channel = clientChannelAt(event, local);
    return channel ? xrtSshChannelIoQueued(&channel->Io, stream) : 0;
}

int xl6SshClientChannelFlush(XL6SshClientEvent* event, uint32 local, uint32 stream)
{
    if (!clientWritable(event)) return XSSH_ERROR_STATE;
    xsshchannel* channel = clientChannelAt(event, local);
    return channel ? xrtSshClientChannelFlush(&event->client->value, channel, stream) : XSSH_ERROR_ARGUMENT;
}

int xl6SshClientChannelAdjust(XL6SshClientEvent* event, uint32 local)
{
    if (!clientWritable(event)) return XSSH_ERROR_STATE;
    xsshchannel* channel = clientChannelAt(event, local);
    return channel ? xrtSshClientChannelAdjust(&event->client->value, channel) : XSSH_ERROR_ARGUMENT;
}

int xl6SshClientChannelEof(XL6SshClientEvent* event, uint32 local)
{
    if (!clientWritable(event)) return XSSH_ERROR_STATE;
    xsshchannel* channel = clientChannelAt(event, local);
    return channel ? xrtSshClientChannelEof(&event->client->value, channel) : XSSH_ERROR_ARGUMENT;
}

int xl6SshClientChannelClose(XL6SshClientEvent* event, uint32 local)
{
    if (!clientWritable(event)) return XSSH_ERROR_STATE;
    xsshchannel* channel = clientChannelAt(event, local);
    return channel ? xrtSshClientChannelClose(&event->client->value, channel) : XSSH_ERROR_ARGUMENT;
}

int xl6SshClientSessionOpen(XL6SshClientEvent* event, uint32* local)
{
    *local = 0;
    if (!clientWritable(event)) return XSSH_ERROR_STATE;
    xsshchannel* channel = NULL;
    int code = xrtSshClientSessionOpen(&event->client->value, &channel);
    if (code == XSSH_OK) *local = channel->Core.Local;
    return code;
}

int xl6SshClientSessionRequest(XL6SshClientEvent* event, uint32 local, xstrview name, xbytesview fields, bool wantReply, uint64 token)
{
    if (!clientWritable(event)) return XSSH_ERROR_STATE;
    xsshchannel* channel = clientChannelAt(event, local);
    if (!channel) return XSSH_ERROR_ARGUMENT;
    return xrtSshClientSessionRequest(&event->client->value, channel, name, fields, wantReply, token);
}

int xl6SshClientSessionEnv(XL6SshClientEvent* event, uint32 local, xbytesview name, xbytesview value, bool wantReply, uint64 token)
{
    if (!clientWritable(event)) return XSSH_ERROR_STATE;
    xsshchannel* channel = clientChannelAt(event, local);
    if (!channel) return XSSH_ERROR_ARGUMENT;
    return xrtSshClientSessionEnv(&event->client->value, channel, name, value, wantReply, token);
}

int xl6SshClientSessionShell(XL6SshClientEvent* event, uint32 local, bool wantReply, uint64 token)
{
    if (!clientWritable(event)) return XSSH_ERROR_STATE;
    xsshchannel* channel = clientChannelAt(event, local);
    if (!channel) return XSSH_ERROR_ARGUMENT;
    return xrtSshClientSessionShell(&event->client->value, channel, wantReply, token);
}

int xl6SshClientSessionExec(XL6SshClientEvent* event, uint32 local, xbytesview command, bool wantReply, uint64 token)
{
    if (!clientWritable(event)) return XSSH_ERROR_STATE;
    xsshchannel* channel = clientChannelAt(event, local);
    if (!channel) return XSSH_ERROR_ARGUMENT;
    return xrtSshClientSessionExec(&event->client->value, channel, command, wantReply, token);
}

int xl6SshClientSessionSubsystem(XL6SshClientEvent* event, uint32 local, xbytesview subsystem, bool wantReply, uint64 token)
{
    if (!clientWritable(event)) return XSSH_ERROR_STATE;
    xsshchannel* channel = clientChannelAt(event, local);
    if (!channel) return XSSH_ERROR_ARGUMENT;
    return xrtSshClientSessionSubsystem(&event->client->value, channel, subsystem, wantReply, token);
}

int xl6SshClientSessionSignal(XL6SshClientEvent* event, uint32 local, xstrview name)
{
    if (!clientWritable(event)) return XSSH_ERROR_STATE;
    xsshchannel* channel = clientChannelAt(event, local);
    if (!channel) return XSSH_ERROR_ARGUMENT;
    return xrtSshClientSessionSignal(&event->client->value, channel, name);
}

int xl6SshClientSessionBreak(XL6SshClientEvent* event, uint32 local, uint32 lengthMs, bool wantReply, uint64 token)
{
    if (!clientWritable(event)) return XSSH_ERROR_STATE;
    xsshchannel* channel = clientChannelAt(event, local);
    if (!channel) return XSSH_ERROR_ARGUMENT;
    return xrtSshClientSessionBreak(&event->client->value, channel, lengthMs, wantReply, token);
}

int xl6SshClientSessionPty(XL6SshClientEvent* event, uint32 local, xbytesview terminal, uint32 columns, uint32 rows, uint32 width, uint32 height, xbytesview modes, bool wantReply, uint64 token)
{
    if (!clientWritable(event)) return XSSH_ERROR_STATE;
    xsshchannel* channel = clientChannelAt(event, local);
    if (!channel) return XSSH_ERROR_ARGUMENT;
    return xrtSshClientSessionPty(&event->client->value, channel, terminal, columns, rows, width, height, modes, wantReply, token);
}

int xl6SshClientSessionResize(XL6SshClientEvent* event, uint32 local, uint32 columns, uint32 rows, uint32 width, uint32 height)
{
    if (!clientWritable(event)) return XSSH_ERROR_STATE;
    xsshchannel* channel = clientChannelAt(event, local);
    if (!channel) return XSSH_ERROR_ARGUMENT;
    return xrtSshClientSessionResize(&event->client->value, channel, columns, rows, width, height);
}

int xl6SshClientDirectTcpipOpen(XL6SshClientEvent* event, xbytesview host, uint32 port, xbytesview originator, uint32 originPort, uint32* local)
{
    *local = 0;
    if (!clientWritable(event)) return XSSH_ERROR_STATE;
    if (port > UINT16_MAX || originPort > UINT16_MAX) return XSSH_ERROR_ARGUMENT;
    xsshchannel* channel = NULL;
    int code = xrtSshClientDirectTcpipOpen(&event->client->value, host, port, originator, originPort, &channel);
    if (code == XSSH_OK) *local = channel->Core.Local;
    return code;
}

int xl6SshClientForwardedTcpipAccept(XL6SshClientEvent* event, uint32* local, XL6SshTcpipOpen* result)
{
    *local = 0;
    *result = (XL6SshTcpipOpen){0};
    const xsshchannelopen* incoming = clientIncoming(event);
    if (!incoming) return XSSH_ERROR_STATE;
    xsshclient* client = &event->client->value;
    const xsshsessiontcppacket* packet = event->packet ? event->packet :
        xrtSshSessionStreamPacket(xrtSshClientStream(client));
    if (!packet) return XSSH_ERROR_STATE;
    xsshchannel* channel = NULL;
    xsshtcpipopen fields;
    int code = xrtSshClientForwardedTcpipAccept(client, incoming, &fields, &channel);
    if (code != XSSH_OK) return code;
    /* Ranges are relative to the copy returned by ClientEvent.packet. */
    const void* base = packet->Session.Payload.Data;
    *local = channel->Core.Local;
    result->Sender = incoming->Sender;
    result->Window = incoming->Window;
    result->MaxPacket = incoming->MaxPacket;
    result->Host = xl6SshMessageRange(base, fields.Host.Data, fields.Host.Size);
    result->Port = fields.Port;
    result->Originator = xl6SshMessageRange(base, fields.Originator.Data, fields.Originator.Size);
    result->OriginatorPort = fields.OriginatorPort;
    return XSSH_OK;
}

int xl6SshClientTcpipForward(XL6SshClientEvent* event, xbytesview address, uint32 port, uint64 token)
{
    if (!clientWritable(event)) return XSSH_ERROR_STATE;
    if (port > UINT16_MAX) return XSSH_ERROR_ARGUMENT;
    return xrtSshClientTcpipForward(&event->client->value, address, port, token);
}

int xl6SshClientTcpipForwardCancel(XL6SshClientEvent* event, xbytesview address, uint32 port, uint64 token)
{
    if (!clientWritable(event)) return XSSH_ERROR_STATE;
    if (port > UINT16_MAX) return XSSH_ERROR_ARGUMENT;
    return xrtSshClientTcpipForwardCancel(&event->client->value, address, port, token);
}

/* Create native waits on the owning Worker. Hand off each result once to
 * a language handle on the thread that will actually use it. No event or
 * channel pointer crosses the callback boundary. */
static xatomic64 nextWaitId;

static void lockWaits(XL6SshClient* self)
{
    while (xrtAtomic32Exchange(&self->waitLock, 1, XMEMORY_ACQUIRE)) xrtThreadYield();
}

static void unlockWaits(XL6SshClient* self)
{
    xrtAtomic32Store(&self->waitLock, 0, XMEMORY_RELEASE);
}

static bool requestFutureClose(void* raw)
{
    xfuture* future = raw;
    if (xrtFutureState(future) == XFUTURE_PENDING) (void)xrtFutureCancel(future);
    return true;
}

void xl6SshClientFutureDrop(xfuture* future)
{
    if (!future) return;
    (void)requestFutureClose(future);
    xrtFutureDestroy(future);
}

static bool destroyClientFuture(void* raw)
{
    xl6SshClientFutureDrop(raw);
    return true;
}

static bool traceClientFuture(const void* raw, XL6_ModuleOwnershipVisit visit, void* context)
{
    return visit(xrtFutureOwnership(raw), context);
}

const XL6_ForeignViewDescriptorV1 xl6SshClientFuturePolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xssh.client.future", .watchAlignment = 1, .callAlignment = 1,
    .TraceRaw = traceClientFuture, .RequestClose = requestFutureClose,
    .Destroy = destroyClientFuture, .DestroyUnadopted = destroyClientFuture
};

int xl6SshClientFutureState(xfuture* future)
{
    return xrtFutureState(future);
}

int xl6SshClientFutureWait(xfuture* future, int64 timeout)
{
    if (timeout < -1) return XWAIT_ERROR;
    return xrtFutureWaitFor(future, timeout);
}

bool xl6SshClientFutureCancel(xfuture* future)
{
    return xrtFutureCancel(future);
}

bool xl6SshClientFutureError(xfuture* future)
{
    const xerror* cause = xrtFutureError(future);
    if (!cause) return true;
    xrtSetError(cause);
    return false;
}

/* Ownership traversal already excludes concurrent mutation. */
bool xl6SshClientTraceWaits(const XL6SshClient* self, xrtownershipvisitor visit, void* context)
{
    for (const XL6SshWaitBlock* block = &self->waits; block; block = block->next)
        for (size_t i = 0; i < XL6_SSH_WAIT_BLOCK_SIZE; ++i)
            if (block->slots[i].future && !visit(xrtFutureOwnership(block->slots[i].future), context)) return false;
    return true;
}

/* Called with the last stream credit. Leave completed results available
 * through network Close until the application retires the client shell. */
void xl6SshClientDropWaits(XL6SshClient* self)
{
    XL6SshWaitBlock* block = &self->waits;
    while (block) {
        XL6SshWaitBlock* next = block->next;
        for (size_t i = 0; i < XL6_SSH_WAIT_BLOCK_SIZE; ++i) xl6SshClientFutureDrop(block->slots[i].future);
        if (block != &self->waits) xrtFree(block);
        block = next;
    }
}

static XL6SshWaitSlot* findWait(XL6SshClient* self, uint64 id)
{
    for (XL6SshWaitBlock* block = &self->waits; block; block = block->next)
        for (size_t i = 0; i < XL6_SSH_WAIT_BLOCK_SIZE; ++i)
            if (block->slots[i].id == id) return &block->slots[i];
    return NULL;
}

static uint64 publishWait(XL6SshClient* self, xfuture* future)
{
    if (!future) return 0;
    xrtownershipscope scope = {0};
    if (!xrtOwnershipMutationBegin(&scope)) {
        xl6SshClientFutureDrop(future);
        return 0;
    }
    uint64 id = 0;
    lockWaits(self);
    XL6SshWaitSlot* slot = findWait(self, 0);
    XL6SshWaitBlock* extra = NULL;
    if (!slot) {
        /* Only the Worker publishes. A consumer may free a slot while
         * we allocate, so check again before installing another block. */
        unlockWaits(self);
        extra = xrtCalloc(1, sizeof(*extra));
        lockWaits(self);
        if (extra) {
            slot = findWait(self, 0);
            if (!slot) {
                extra->next = self->waits.next;
                self->waits.next = extra;
                slot = &extra->slots[0];
                extra = NULL;
            }
        }
    }
    if (slot) {
        do { id = xrtAtomic64FetchAdd(&nextWaitId, 1, XMEMORY_RELAXED) + 1; } while (!id);
        slot->future = future;
        slot->id = id;
    }
    unlockWaits(self);
    if (extra) xrtFree(extra);
    if (!xrtOwnershipScopeEnd(&scope)) abort();
    if (!id) {
        xerror* saved = xrtTakeError();
        xl6SshClientFutureDrop(future);
        xrtSetErrorTake(saved);
    }
    return id;
}

static xfuture* claimWait(XL6SshClient* self, uint64 id)
{
    xfuture* result = NULL;
    if (!id) return NULL;
    xrtownershipscope scope = {0};
    if (!xrtOwnershipMutationBegin(&scope)) return NULL;
    lockWaits(self);
    XL6SshWaitSlot* slot = findWait(self, id);
    if (slot) {
        result = slot->future;
        *slot = (XL6SshWaitSlot){0};
    }
    unlockWaits(self);
    if (!xrtOwnershipScopeEnd(&scope)) abort();
    return result;
}

int xl6SshClientTakeFuture(XL6SshClient* self, uint64 id, xfuture** output)
{
    *output = NULL;
    if (xrtNetEngineCurrent(self->link.engine)) {
        xrtSetErrorKind(XERR_STATE);
        return -1;
    }
    *output = claimWait(self, id);
    if (*output) return 0;
    xrtSetErrorKind(XERR_ARGUMENT);
    return -1;
}

bool xl6SshClientDiscardWait(XL6SshClientEvent* event, uint64 id)
{
    xfuture* future = claimWait(event->client, id);
    if (!future) return false;
    xl6SshClientFutureDrop(future);
    return true;
}

static bool clientCanWait(XL6SshClientEvent* event)
{
    if (!event->client->building && xrtSshClientIsCurrent(&event->client->value)) return true;
    xrtSetErrorKind(XERR_STATE);
    return false;
}

uint64 xl6SshClientWaitAsync(XL6SshClientEvent* event, uint32 condition)
{
    if (!clientCanWait(event)) return 0;
    return publishWait(event->client, xrtSshClientWaitAsync(&event->client->value, condition));
}

uint64 xl6SshClientGlobalReplyAsync(XL6SshClientEvent* event, uint64 token)
{
    if (!clientCanWait(event)) return 0;
    return publishWait(event->client, xrtSshClientGlobalReplyAsync(&event->client->value, token));
}

uint64 xl6SshClientChannelWaitAsync(XL6SshClientEvent* event, uint32 local, uint32 condition)
{
    if (!clientCanWait(event)) return 0;
    xsshchannel* channel = clientChannelAt(event, local);
    return publishWait(event->client, xrtSshClientChannelWaitAsync(&event->client->value, channel, condition));
}

uint64 xl6SshClientChannelReadAsync(XL6SshClientEvent* event, uint32 local, uint32 stream)
{
    if (!clientCanWait(event)) return 0;
    xsshchannel* channel = clientChannelAt(event, local);
    return publishWait(event->client, xrtSshClientChannelReadAsync(&event->client->value, channel, stream));
}

uint64 xl6SshClientChannelReplyAsync(XL6SshClientEvent* event, uint32 local, uint64 token)
{
    if (!clientCanWait(event)) return 0;
    xsshchannel* channel = clientChannelAt(event, local);
    return publishWait(event->client, xrtSshClientChannelReplyAsync(&event->client->value, channel, token));
}