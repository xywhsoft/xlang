#include "mail_probe.h"
#include <__xl_runtime/xl6_native_handle.h>
#include <__xl_runtime/xl6_execution_resource.h>
#include <xl_foreign_net.h>
#include "mail_deadlines.h"
#define XMAIL_MODULE_MAIL_NET
#define XMAIL_IMPLEMENTATION
#include "../vendor/xmail.h"

/* Keep one absolute deadline across the complete exchange. Three-byte reads
 * and four-byte writes force the transport to handle partial lines and sends. */
static int runTransport(xnetengine* engine, xnetresolver* resolver, uint16 port)
{
    xmailnetconfig cfg;
    xrtMailNetConfigInit(&cfg);
    cfg.Host = "127.0.0.1";
    cfg.Engine = engine;
    cfg.Resolver = resolver;
    cfg.Port = 0;
    if (xrtMailNetConfigValid(&cfg)) return 5;
    xrtClearError();
    cfg.Port = port;
    cfg.ReadChunk = 3;
    cfg.WriteChunk = 4;
    if (!xrtMailNetConfigValid(&cfg)) return 6;
    __xmailtransport t = {0};
    int result = 7;
    xstrview line;
    if (__xrtMailTransportOpen(&t, &cfg, __xrtWaitAfter(0), NULL)) goto done;
    if (!xrtGetError() || xrtErrorKind(xrtGetError()) != XERR_TIMEOUT) goto done;
    xrtClearError();
    __xrtMailTransportDestroy(&t);
    double deadline = __xrtWaitAfter(8000);
    result = 8;
    if (!__xrtMailTransportOpen(&t, &cfg, deadline, NULL)) goto done;
    result = 9;
    if (!__xrtMailTransportLine(&t, &line, deadline, NULL)
        || line.Size != 9 || memcmp(line.Data, "220 ready", 9)) goto done;
    result = 10;
    if (!__xrtMailTransportSend(&t, "EHLO test\r\n", 11, deadline, NULL)) goto done;
    result = 11;
    if (!__xrtMailTransportLine(&t, &line, deadline, NULL)
        || line.Size != 6 || memcmp(line.Data, "250 ok", 6)) goto done;
    result = 12;
    if (!__xrtMailTransportClose(&t, deadline)) goto done;
    result = 0;
done:
    __xrtMailTransportDestroy(&t);
    return result;
}

/* Both managed owners stay pinned until the transport has been destroyed. */
int mailLoopback(xvalue* engine, xvalue* resolver, uint16 port)
{
    int code = 1;
    const xstrview handle = XRT_STR_LITERAL("handle");
    XL6_NativeHandleAccessV1 e = {0}, r = {0};
    XL6_ExecutionScopeV1 es = {0}, rs = {0};
    if (!xl6NativeHandleAccessBeginV1(xrtValueObjectGet(engine, handle), xl6NetEngineHandlePolicyV1Get(),
        XL6_NATIVE_HANDLE_ACCESS_CALL_V1, &e)) return code;
    code = 2;
    if (!xl6NativeHandleAccessBeginV1(xrtValueObjectGet(resolver, handle), xl6NetResolverHandlePolicyV1Get(),
        XL6_NATIVE_HANDLE_ACCESS_CALL_V1, &r)) goto endEngine;
    code = 3;
    if (!xl6ExecutionResourceEnterV1(e.raw, true, &es)) goto endResolver;
    code = 4;
    if (xl6ExecutionResourceEnterV1(r.raw, true, &rs)) {
        code = runTransport(es.engine, rs.resolver, port);
        xl6ExecutionResourceLeaveV1(&rs);
    }
    xl6ExecutionResourceLeaveV1(&es);
endResolver:
    xl6NativeHandleAccessEndV1(&r);
endEngine:
    xl6NativeHandleAccessEndV1(&e);
    return code;
}
