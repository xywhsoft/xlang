#include "xlang_xmail_net.h"
#include <__xl_runtime/xl6_native_handle.h>
#include <__xl_runtime/xl6_execution_resource.h>
#include <__xl_runtime/xl_foreign_error.h>
#include <xl_foreign_net.h>
#include <string.h>

/* The native config, including the NUL-terminated host, is borrowed only
 * while both execution resources and the optional TLS context are pinned. */
static bool checkNetwork(xnetengine* engine, const xtlsclientconfig* session, void* raw)
{
    xmailnetconfig* cfg = raw;
    cfg->Engine = engine;
    if (session) cfg->Tls = *session;
    return xrtMailNetConfigValid(cfg);
}

static bool validateNetwork(xvalue* engine, xvalue* resolver, xstrview host, uint16 port,
    const XL6MailNetConfig* options, xvalue* context)
{
    const xstrview key = XRT_STR_LITERAL("handle");
    XL6_NativeHandleAccessV1 access = {0};
    if (!xl6NativeHandleAccessBeginV1(xrtValueObjectGet(resolver, key), xl6NetResolverHandlePolicyV1Get(),
            XL6_NATIVE_HANDLE_ACCESS_CALL_V1, &access)) return false;

    bool ok = false;
    XL6_ExecutionScopeV1 scope = {0};
    bool entered = xl6ExecutionResourceEnterV1(access.raw, true, &scope);
    if (entered) {
        xmailnetconfig cfg = {0};
        char name[XMAIL_NET_HOST_MAX + 1];
        if (host.Size && host.Size <= XMAIL_NET_HOST_MAX && !memchr(host.Data, 0, host.Size)) {
            memcpy(name, host.Data, host.Size);
            name[host.Size] = 0;
            cfg.Host = name;
        }
        cfg.Resolver = scope.resolver;
        cfg.Port = port;
        cfg.Security = options->Security;
        cfg.LineLimit = options->LineLimit;
        cfg.ReadChunk = options->ReadChunk;
        cfg.WriteChunk = options->WriteChunk;
        cfg.Dial = options->Dial;
        cfg.TlsStream = options->TlsStream;
        cfg.TlsTimeout = options->TlsTimeout;
        ok = xl6ForeignNetClientVisitV1(xrtValueObjectGet(engine, key),
            context ? xrtValueObjectGet(context, key) : NULL, checkNetwork, &cfg);
    }
    if (entered) xl6ExecutionResourceLeaveV1(&scope);
    bool ended = xl6NativeHandleAccessEndV1(&access);
    return ok && ended;
}

/* A predicate consumes its own validation errors. In particular, a rejected
 * option must not turn the next successful execution-scope cleanup into a
 * failure, and the caller's existing diagnostic belongs to the caller. */
bool xl6MailNetConfigValid(xvalue* engine, xvalue* resolver, xstrview host, uint16 port,
    const XL6MailNetConfig* options, xvalue* context)
{
    xl6_error_scope errors = {0};
    if (!xl6ErrorScopeBegin(&errors)) return false;
    bool valid = validateNetwork(engine, resolver, host, port, options, context);
    xl6_error_result result = xl6ErrorScopeEnd(&errors);
    if (result.error) xrtErrorFree(result.error);
    return valid && result.ok;
}
