#include "xlang_ximap_session.h"
#include <__xl_runtime/xl6_execution_resource.h>
#include <__xl_runtime/xl_foreign_error.h>
#include <xl_foreign_net.h>
#include <string.h>

void xl6ImapDestroy(XL6ImapSession* session)
{
    if (!session) return;
    if (session->Client) xrtImapClientDestroy(session->Client);
    if (session->Engine) xrtValueRelease(session->Engine);
    xrtFree(session);
}

static bool dropClient(void* raw)
{
    xl6ImapDestroy(raw);
    return true;
}

static bool traceClient(const void* raw, XL6_ModuleOwnershipVisit visit, void* data)
{
    const XL6ImapSession* session = raw;
    return visit(xrtValueOwnership(session->Engine), data);
}

const XL6_ForeignViewDescriptorV1 xl6ImapClientPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "ximap.client", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = dropClient, .TraceRaw = traceClient
};

int xl6ImapConfigInit(XL6ImapConfig* output)
{
    ximapclientconfig cfg;
    xrtImapClientConfigInit(&cfg);
    const xmailnetconfig* net = &cfg.Net;
    output->Net = (XL6MailNetConfig){net->Security, net->LineLimit, net->ReadChunk,
        net->WriteChunk, net->Dial, net->TlsStream, net->TlsTimeout};
    output->Port = net->Port;
    output->CommandLineLimit = cfg.CommandLineLimit;
    return 1;
}

typedef struct ImapOpening {
    ximapclientconfig Config;
    int64 Timeout;
    xcancel* Cancel;
    XL6ImapSession* Owner;
} ImapOpening;

static bool dial(xnetengine* engine, const xtlsclientconfig* tls, void* data)
{
    ImapOpening* attempt = data;
    attempt->Config.Net.Engine = engine;
    if (tls) attempt->Config.Net.Tls = *tls;
    if (!attempt->Owner) return xrtImapClientConfigValid(&attempt->Config);
    attempt->Owner->Client = xrtImapClientOpen(&attempt->Config, attempt->Timeout, attempt->Cancel);
    return attempt->Owner->Client != NULL;
}

/* Config and host are borrowed only during validation or Open.
 * Once connected the stream's engine remains reachable through the owner. */
static bool visitEndpoint(xvalue* engine, xvalue* resolver, xstrview host, const XL6ImapConfig* options,
    xvalue* context, ImapOpening* attempt)
{
    const xstrview handle = XRT_STR_LITERAL("handle");
    XL6_NativeHandleAccessV1 access = {0};
    if (!xl6NativeHandleAccessBeginV1(xrtValueObjectGet(resolver, handle), xl6NetResolverHandlePolicyV1Get(),
            XL6_NATIVE_HANDLE_ACCESS_CALL_V1, &access)) return false;
    XL6_ExecutionScopeV1 scope = {0};
    bool entered = xl6ExecutionResourceEnterV1(access.raw, true, &scope);
    bool ok = false;
    if (entered) {
        ximapclientconfig* cfg = &attempt->Config;
        xrtImapClientConfigInit(cfg);
        cfg->CommandLineLimit = options->CommandLineLimit;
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

bool xl6ImapConfigValid(xvalue* engine, xvalue* resolver, xstrview host, const XL6ImapConfig* options,
    xvalue* context)
{
    xl6_error_scope errors = {0};
    if (!xl6ErrorScopeBegin(&errors)) return false;
    ImapOpening attempt = {0};
    return endPredicate(&errors, visitEndpoint(engine, resolver, host, options, context, &attempt));
}

int xl6ImapOpen(xvalue* engine, xvalue* resolver, xstrview host, const XL6ImapConfig* options,
    int64 timeout, xvalue* context, xvalue* cancel, XL6ImapSession** output)
{
    *output = NULL;
    XL6_NativeHandleAccessV1 access = {0};
    if (!xl6ImapBorrowCancel(cancel, &access)) return -1;
    XL6ImapSession* session = xrtCalloc(1, sizeof(*session));
    if (session) session->Engine = xrtValueRetain(xrtValueObjectGet(engine, XRT_STR_LITERAL("handle")));
    ImapOpening attempt = {0};
    attempt.Owner = session;
    attempt.Timeout = timeout;
    attempt.Cancel = access.raw;
    bool ok = session && session->Engine &&
        visitEndpoint(engine, resolver, host, options, context, &attempt);
    if (!xl6ImapFinish(&access, ok)) {
        xerror* error = xrtTakeError();
        xl6ImapDestroy(session);
        if (error) xrtSetErrorTake(error);
        return -1;
    }
    *output = session;
    return 0;
}

int xl6ImapAuthConfigInit(XL6ImapAuth* output)
{
    ximapauthconfig auth;
    xrtImapAuthConfigInit(&auth);
    *output = (XL6ImapAuth){auth.Method, auth.InitialResponse, auth.AllowPlaintext};
    return 1;
}

static ximapauthconfig authConfig(const XL6ImapAuth* options, xstrview username,
    xstrview secret, xstrview authorizationId)
{
    return (ximapauthconfig){options->Method, username, secret, authorizationId,
        options->InitialResponse, options->AllowPlaintext};
}

bool xl6ImapAuthConfigValid(const XL6ImapAuth* options, xstrview username,
    xstrview secret, xstrview authorizationId)
{
    xl6_error_scope errors = {0};
    if (!xl6ErrorScopeBegin(&errors)) return false;
    ximapauthconfig cfg = authConfig(options, username, secret, authorizationId);
    return endPredicate(&errors, xrtImapAuthConfigValid(&cfg));
}

bool xl6ImapAuth(XL6ImapSession* session, const XL6ImapAuth* options, xstrview username,
    xstrview secret, xstrview authorizationId, int64 timeout, xvalue* cancel)
{
    XL6_NativeHandleAccessV1 access = {0};
    if (!xl6ImapBorrowCancel(cancel, &access)) return false;
    ximapauthconfig cfg = authConfig(options, username, secret, authorizationId);
    return xl6ImapFinish(&access, xrtImapClientAuth(session->Client, &cfg, timeout, access.raw));
}

bool xl6ImapCompressConfigValid(const ximapcompressconfig* options)
{
    xl6_error_scope errors = {0};
    if (!xl6ErrorScopeBegin(&errors)) return false;
    return endPredicate(&errors, xrtImapCompressConfigValid(options));
}
