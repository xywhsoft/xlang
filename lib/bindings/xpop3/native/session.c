#include "xlang_xpop3_session.h"
#include <__xl_runtime/xl6_execution_resource.h>
#include <__xl_runtime/xl_foreign_error.h>
#include <xl_foreign_net.h>
#include <string.h>

void xl6Pop3Destroy(XL6Pop3Session* session)
{
    if (!session) return;
    if (session->Client) xrtPop3ClientDestroy(session->Client);
    if (session->Engine) xrtValueRelease(session->Engine);
    xrtFree(session);
}

static bool dropClient(void* raw)
{
    xl6Pop3Destroy(raw);
    return true;
}

static bool traceClient(const void* raw, XL6_ModuleOwnershipVisit visit, void* data)
{
    const XL6Pop3Session* session = raw;
    return visit(xrtValueOwnership(session->Engine), data);
}

const XL6_ForeignViewDescriptorV1 xl6Pop3ClientPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xpop3.client", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = dropClient, .TraceRaw = traceClient
};

void xl6Pop3DropReply(XL6Pop3Response* reply)
{
    xrtFree(reply);
}

static bool dropReply(void* raw)
{
    xl6Pop3DropReply(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6Pop3ReplyPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xpop3.reply", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = dropReply
};

/* Source holds the entire reply, Text is its suffix. */
static int snapshot(const xpop3reply* reply, XL6Pop3Response** output)
{
    if (reply->Source.Size > SIZE_MAX - sizeof(XL6Pop3Response) || reply->Text.Size > reply->Source.Size) {
        xrtSetErrorKind(XERR_RANGE);
        return -1;
    }
    XL6Pop3Response* copy = xrtMalloc(sizeof(*copy) + reply->Source.Size);
    if (!copy) return -1;
    copy->Ok = reply->Ok;
    copy->Size = reply->Source.Size;
    copy->TextSize = reply->Text.Size;
    if (copy->Size) memcpy(copy->Source, reply->Source.Data, copy->Size);
    *output = copy;
    return 0;
}

int xl6Pop3LastReply(XL6Pop3Session* session, XL6Pop3Response** output)
{
    xpop3reply reply;
    *output = NULL;
    if (!xrtPop3ClientLastReply(session->Client, &reply)) return -1;
    return snapshot(&reply, output);
}

int xl6Pop3Receive(XL6Pop3Session* session, int64 timeout, xvalue* cancel, XL6Pop3Response** output)
{
    xpop3reply reply;
    *output = NULL;
    XL6_NativeHandleAccessV1 access = {0};
    if (!xl6Pop3Borrow(cancel, &access)) return -1;
    bool ok = xrtPop3ClientReceive(session->Client, &reply, timeout, access.raw);
    if (!xl6Pop3Finish(&access, ok)) return -1;
    return snapshot(&reply, output);
}

int xl6Pop3CommandReply(XL6Pop3Session* session, xstrview verb, xstrview args,
    int64 timeout, xvalue* cancel, XL6Pop3Response** output)
{
    xpop3reply reply;
    *output = NULL;
    XL6_NativeHandleAccessV1 access = {0};
    if (!xl6Pop3Borrow(cancel, &access)) return -1;
    bool ok = xrtPop3ClientCommand(session->Client, verb, args, &reply, timeout, access.raw);
    if (!xl6Pop3Finish(&access, ok)) return -1;
    return snapshot(&reply, output);
}

int xl6Pop3ConfigInit(XL6Pop3Config* output)
{
    xpop3clientconfig cfg;
    xrtPop3ClientConfigInit(&cfg);
    const xmailnetconfig* net = &cfg.Net;
    output->Net = (XL6MailNetConfig){net->Security, net->LineLimit, net->ReadChunk,
        net->WriteChunk, net->Dial, net->TlsStream, net->TlsTimeout};
    output->Port = net->Port;
    output->ReadCapabilities = cfg.ReadCapabilities;
    return 1;
}

typedef struct Pop3Opening {
    xpop3clientconfig Config;
    int64 Timeout;
    xcancel* Cancel;
    XL6Pop3Session* Owner;
} Pop3Opening;

static bool dial(xnetengine* engine, const xtlsclientconfig* tls, void* data)
{
    Pop3Opening* attempt = data;
    attempt->Config.Net.Engine = engine;
    if (tls) attempt->Config.Net.Tls = *tls;
    if (!attempt->Owner) return xrtPop3ClientConfigValid(&attempt->Config);
    attempt->Owner->Client = xrtPop3ClientOpen(&attempt->Config, attempt->Timeout, attempt->Cancel);
    return attempt->Owner->Client != NULL;
}

/* Config and host are borrowed only during validation or Open.
 * Once connected the stream's engine remains reachable through the owner. */
static bool visitEndpoint(xvalue* engine, xvalue* resolver, xstrview host, const XL6Pop3Config* options,
    xvalue* context, Pop3Opening* attempt)
{
    const xstrview handle = XRT_STR_LITERAL("handle");
    XL6_NativeHandleAccessV1 access = {0};
    if (!xl6NativeHandleAccessBeginV1(xrtValueObjectGet(resolver, handle), xl6NetResolverHandlePolicyV1Get(),
            XL6_NATIVE_HANDLE_ACCESS_CALL_V1, &access)) return false;
    XL6_ExecutionScopeV1 scope = {0};
    bool entered = xl6ExecutionResourceEnterV1(access.raw, true, &scope);
    bool ok = false;
    if (entered) {
        xpop3clientconfig* cfg = &attempt->Config;
        xrtPop3ClientConfigInit(cfg);
        cfg->ReadCapabilities = options->ReadCapabilities;
        char name[XMAIL_NET_HOST_MAX + 1];
        if (host.Size && host.Size <= XMAIL_NET_HOST_MAX && !memchr(host.Data, 0, host.Size)) {
            memcpy(name, host.Data, host.Size);
            name[host.Size] = 0;
            cfg->Net.Host = name;
        }
        cfg->Net.Resolver = scope.resolver;
        cfg->Net.Port = options->Port;
        cfg->Net.Security = options->Net.Security;
        cfg->Net.LineLimit = options->Net.LineLimit;
        cfg->Net.ReadChunk = options->Net.ReadChunk;
        cfg->Net.WriteChunk = options->Net.WriteChunk;
        cfg->Net.Dial = options->Net.Dial;
        cfg->Net.TlsStream = options->Net.TlsStream;
        cfg->Net.TlsTimeout = options->Net.TlsTimeout;
        xvalue* tls = context && xrtValueType(context) != XVALUE_NULL ? xrtValueObjectGet(context, handle) : NULL;
        ok = xl6ForeignNetClientVisitV1(xrtValueObjectGet(engine, handle), tls, dial, attempt);
    }
    xerror* error = ok ? NULL : xrtTakeError();
    if (entered) xl6ExecutionResourceLeaveV1(&scope);
    if (!xl6NativeHandleAccessEndV1(&access)) ok = false;
    if (error) xrtSetErrorTake(error);
    return ok;
}

static bool endPredicate(xl6_error_scope* errors, bool valid)
{
    xl6_error_result result = xl6ErrorScopeEnd(errors);
    if (result.error) xrtErrorFree(result.error);
    return valid && result.ok;
}

bool xl6Pop3ConfigValid(xvalue* engine, xvalue* resolver, xstrview host, const XL6Pop3Config* options,
    xvalue* context)
{
    xl6_error_scope errors = {0};
    if (!xl6ErrorScopeBegin(&errors)) return false;
    Pop3Opening attempt = {0};
    return endPredicate(&errors, visitEndpoint(engine, resolver, host, options, context, &attempt));
}

int xl6Pop3Open(xvalue* engine, xvalue* resolver, xstrview host, const XL6Pop3Config* options,
    int64 timeout, xvalue* context, xvalue* cancel, XL6Pop3Session** output)
{
    *output = NULL;
    XL6_NativeHandleAccessV1 access = {0};
    if (!xl6Pop3Borrow(cancel, &access)) return -1;
    XL6Pop3Session* session = xrtCalloc(1, sizeof(*session));
    if (session) session->Engine = xrtValueRetain(xrtValueObjectGet(engine, XRT_STR_LITERAL("handle")));
    Pop3Opening attempt = {0};
    attempt.Owner = session;
    attempt.Timeout = timeout;
    attempt.Cancel = access.raw;
    bool ok = session && session->Engine &&
        visitEndpoint(engine, resolver, host, options, context, &attempt);
    if (!xl6Pop3Finish(&access, ok)) {
        xerror* error = xrtTakeError();
        xl6Pop3Destroy(session);
        if (error) xrtSetErrorTake(error);
        return -1;
    }
    *output = session;
    return 0;
}

int xl6Pop3AuthConfigInit(XL6Pop3Auth* output)
{
    xpop3authconfig auth;
    xrtPop3AuthConfigInit(&auth);
    *output = (XL6Pop3Auth){auth.Method, auth.InitialResponse, auth.AllowPlaintext};
    return 1;
}

static xpop3authconfig authConfig(const XL6Pop3Auth* options, xstrview username,
    xstrview secret, xstrview authorizationId)
{
    return (xpop3authconfig){options->Method, username, secret, authorizationId,
        options->InitialResponse, options->AllowPlaintext};
}

bool xl6Pop3AuthConfigValid(const XL6Pop3Auth* options, xstrview username,
    xstrview secret, xstrview authorizationId)
{
    xl6_error_scope errors = {0};
    if (!xl6ErrorScopeBegin(&errors)) return false;
    xpop3authconfig cfg = authConfig(options, username, secret, authorizationId);
    return endPredicate(&errors, xrtPop3AuthConfigValid(&cfg));
}

bool xl6Pop3Auth(XL6Pop3Session* session, const XL6Pop3Auth* options, xstrview username,
    xstrview secret, xstrview authorizationId, int64 timeout, xvalue* cancel)
{
    XL6_NativeHandleAccessV1 access = {0};
    if (!xl6Pop3Borrow(cancel, &access)) return false;
    xpop3authconfig cfg = authConfig(options, username, secret, authorizationId);
    return xl6Pop3Finish(&access, xrtPop3ClientAuth(session->Client, &cfg, timeout, access.raw));
}
