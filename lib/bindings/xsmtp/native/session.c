#include "xlang_xsmtp_session.h"
#include <__xl_runtime/xl6_execution_resource.h>
#include <__xl_runtime/xl_foreign_error.h>
#include <xl_foreign_net.h>
#include <string.h>

void xl6SmtpDestroy(XL6SmtpSession* session)
{
    if (!session) return;
    if (session->Client) xrtSmtpClientDestroy(session->Client);
    if (session->Engine) xrtValueRelease(session->Engine);
    xrtFree(session);
}

static bool dropClient(void* raw)
{
    xl6SmtpDestroy(raw);
    return true;
}

static bool traceClient(const void* raw, XL6_ModuleOwnershipVisit visit, void* data)
{
    const XL6SmtpSession* session = raw;
    return visit(xrtValueOwnership(session->Engine), data);
}

const XL6_ForeignViewDescriptorV1 xl6SmtpClientPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xsmtp.client", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = dropClient, .TraceRaw = traceClient
};

void xl6SmtpDropReply(XL6SmtpReply* reply)
{
    xrtFree(reply);
}

static bool dropReply(void* raw)
{
    xl6SmtpDropReply(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6SmtpReplyPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xsmtp.reply", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = dropReply
};

/* The upstream text expires on the next receive. Snapshot just the final
 * line, including non-UTF-8 bytes, before returning the independent owner. */
static int snapshot(const xsmtpreply* reply, XL6SmtpReply** output)
{
    if (reply->Text.Size > SIZE_MAX - sizeof(XL6SmtpReply)) {
        xrtSetErrorKind(XERR_RANGE);
        return -1;
    }
    XL6SmtpReply* copy = xrtMalloc(sizeof(*copy) + reply->Text.Size);
    if (!copy) return -1;
    copy->Code = reply->Code;
    copy->Lines = reply->Lines;
    copy->Size = reply->Text.Size;
    if (copy->Size) memcpy(copy->Text, reply->Text.Data, copy->Size);
    *output = copy;
    return 0;
}

int xl6SmtpLastReply(XL6SmtpSession* session, XL6SmtpReply** output)
{
    xsmtpreply reply;
    *output = NULL;
    if (!xrtSmtpClientLastReply(session->Client, &reply)) return -1;
    return snapshot(&reply, output);
}

int xl6SmtpReceive(XL6SmtpSession* session, int64 timeout, xvalue* cancel, XL6SmtpReply** output)
{
    xsmtpreply reply;
    *output = NULL;
    XL6_NativeHandleAccessV1 access = {0};
    if (!xl6SmtpBorrow(cancel, &access)) return -1;
    bool ok = xrtSmtpClientReceive(session->Client, &reply, timeout, access.raw);
    if (!xl6SmtpFinish(&access, ok)) return -1;
    return snapshot(&reply, output);
}

int xl6SmtpCommandReply(XL6SmtpSession* session, xstrview verb, xstrview args,
    int64 timeout, xvalue* cancel, XL6SmtpReply** output)
{
    xsmtpreply reply;
    *output = NULL;
    XL6_NativeHandleAccessV1 access = {0};
    if (!xl6SmtpBorrow(cancel, &access)) return -1;
    bool ok = xrtSmtpClientCommand(session->Client, verb, args, &reply, timeout, access.raw);
    if (!xl6SmtpFinish(&access, ok)) return -1;
    return snapshot(&reply, output);
}

int xl6SmtpConfigInit(XL6SmtpConfig* output)
{
    xsmtpclientconfig cfg;
    xrtSmtpClientConfigInit(&cfg);
    const xmailnetconfig* net = &cfg.Net;
    output->Net = (XL6MailNetConfig){net->Security, net->LineLimit, net->ReadChunk,
        net->WriteChunk, net->Dial, net->TlsStream, net->TlsTimeout};
    output->Port = net->Port;
    output->ReplyLines = cfg.ReplyLines;
    output->HeloFallback = cfg.HeloFallback;
    return 1;
}

typedef struct SmtpOpening {
    xsmtpclientconfig Config;
    int64 Timeout;
    xcancel* Cancel;
    XL6SmtpSession* Owner;
} SmtpOpening;

static bool dial(xnetengine* engine, const xtlsclientconfig* tls, void* data)
{
    SmtpOpening* attempt = data;
    attempt->Config.Net.Engine = engine;
    if (tls) attempt->Config.Net.Tls = *tls;
    if (!attempt->Owner) return xrtSmtpClientConfigValid(&attempt->Config);
    attempt->Owner->Client = xrtSmtpClientOpen(&attempt->Config, attempt->Timeout, attempt->Cancel);
    return attempt->Owner->Client != NULL;
}

/* Config, hello and host are borrowed only during validation or Open.
 * Once connected the stream's engine remains reachable through the owner. */
static bool visitEndpoint(xvalue* engine, xvalue* resolver, xstrview host, const XL6SmtpConfig* options,
    xstrview hello, xvalue* context, SmtpOpening* attempt)
{
    const xstrview handle = XRT_STR_LITERAL("handle");
    XL6_NativeHandleAccessV1 access = {0};
    if (!xl6NativeHandleAccessBeginV1(xrtValueObjectGet(resolver, handle), xl6NetResolverHandlePolicyV1Get(),
            XL6_NATIVE_HANDLE_ACCESS_CALL_V1, &access)) return false;
    XL6_ExecutionScopeV1 scope = {0};
    bool entered = xl6ExecutionResourceEnterV1(access.raw, true, &scope);
    bool ok = false;
    if (entered) {
        xsmtpclientconfig* cfg = &attempt->Config;
        xrtSmtpClientConfigInit(cfg);
        cfg->Hello = hello;
        cfg->ReplyLines = options->ReplyLines;
        cfg->HeloFallback = options->HeloFallback;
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

bool xl6SmtpConfigValid(xvalue* engine, xvalue* resolver, xstrview host, const XL6SmtpConfig* options,
    xstrview hello, xvalue* context)
{
    xl6_error_scope errors = {0};
    if (!xl6ErrorScopeBegin(&errors)) return false;
    SmtpOpening attempt = {0};
    return endPredicate(&errors, visitEndpoint(engine, resolver, host, options, hello, context, &attempt));
}

int xl6SmtpOpen(xvalue* engine, xvalue* resolver, xstrview host, const XL6SmtpConfig* options,
    xstrview hello, int64 timeout, xvalue* context, xvalue* cancel, XL6SmtpSession** output)
{
    *output = NULL;
    XL6_NativeHandleAccessV1 access = {0};
    if (!xl6SmtpBorrow(cancel, &access)) return -1;
    XL6SmtpSession* session = xrtCalloc(1, sizeof(*session));
    if (session) session->Engine = xrtValueRetain(xrtValueObjectGet(engine, XRT_STR_LITERAL("handle")));
    SmtpOpening attempt = {0};
    attempt.Owner = session;
    attempt.Timeout = timeout;
    attempt.Cancel = access.raw;
    bool ok = session && session->Engine &&
        visitEndpoint(engine, resolver, host, options, hello, context, &attempt);
    if (!xl6SmtpFinish(&access, ok)) {
        xerror* error = xrtTakeError();
        xl6SmtpDestroy(session);
        if (error) xrtSetErrorTake(error);
        return -1;
    }
    *output = session;
    return 0;
}

int xl6SmtpAuthConfigInit(XL6SmtpAuth* output)
{
    xsmtpauthconfig auth;
    xrtSmtpAuthConfigInit(&auth);
    *output = (XL6SmtpAuth){auth.Method, auth.InitialResponse, auth.AllowPlaintext};
    return 1;
}

static xsmtpauthconfig authConfig(const XL6SmtpAuth* options, xstrview username,
    xstrview secret, xstrview authorizationId)
{
    return (xsmtpauthconfig){options->Method, username, secret, authorizationId,
        options->InitialResponse, options->AllowPlaintext};
}

bool xl6SmtpAuthConfigValid(const XL6SmtpAuth* options, xstrview username,
    xstrview secret, xstrview authorizationId)
{
    xl6_error_scope errors = {0};
    if (!xl6ErrorScopeBegin(&errors)) return false;
    xsmtpauthconfig cfg = authConfig(options, username, secret, authorizationId);
    return endPredicate(&errors, xrtSmtpAuthConfigValid(&cfg));
}

bool xl6SmtpAuth(XL6SmtpSession* session, const XL6SmtpAuth* options, xstrview username,
    xstrview secret, xstrview authorizationId, int64 timeout, xvalue* cancel)
{
    XL6_NativeHandleAccessV1 access = {0};
    if (!xl6SmtpBorrow(cancel, &access)) return false;
    xsmtpauthconfig cfg = authConfig(options, username, secret, authorizationId);
    return xl6SmtpFinish(&access, xrtSmtpClientAuth(session->Client, &cfg, timeout, access.raw));
}
