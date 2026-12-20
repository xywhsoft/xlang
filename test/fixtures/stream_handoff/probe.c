#include "probe.h"
#include <__xl_runtime/xl6_foreign_resource.h>

typedef struct Probe {
    xvalue* owner;
    xvalue* pending;
    int calls;
    bool take;
} Probe;

static bool rejected(void)
{
    xrtSetErrorKind(XERR_PROTOCOL);
    return false;
}

static bool tcp(xnetstream* stream, xnetbuf* pending, void* data)
{
    Probe* state = data;
    ++state->calls;
    if (!xrtNetWorkerIsCurrent(xrtNetStreamWorker(stream)) || pending->Size != 3) return false;
    if (!state->take) return rejected();
    if (!xrtNetStreamAbort(stream)) return false;
    xrtNetBufClear(pending);
    xrtNetStreamDestroy(stream);
    return true;
}

static bool secure(xtlsstream* stream, xnetbuf* pending, void* data)
{
    Probe* state = data;
    ++state->calls;
    if (!xrtNetWorkerIsCurrent(xrtNetStreamWorker(xrtTlsStreamTransport(stream))) || pending->Size != 3)
        return false;
    if (!state->take) return rejected();
    if (!xrtTlsStreamAbort(stream)) return false;
    xrtNetBufClear(pending);
    xrtTlsStreamDestroy(stream);
    return true;
}

static bool expectFailure(bool moved, int kind)
{
    const xerror* error = xrtGetError();
    bool expected = !moved && error && (int)xrtErrorKind(error) == kind;
    xrtClearError();
    return expected;
}

static bool duringVisit(xnetstream* stream, void* data)
{
    Probe* p = data;
    (void)stream;
    return expectFailure(xl6ForeignTcpHandoffV1(p->owner, p->pending, tcp, p), XERR_STATE);
}

static xvalue* handle(xvalue* object)
{
    return xrtValueObjectGet(object, XRT_STR_LITERAL("handle"));
}

bool tryTcpMove(xvalue* stream, xvalue* buffer, int mode)
{
    Probe p = {handle(stream), handle(buffer), 0, mode == 1};
    if (mode == 0) {
        if (!expectFailure(xl6ForeignTcpHandoffV1(p.owner, p.pending, NULL, &p), XERR_ARGUMENT) ||
            !expectFailure(xl6ForeignTcpHandoffV1(p.owner, p.owner, tcp, &p), XERR_TYPE) ||
            !expectFailure(xl6ForeignTlsHandoffV1(p.owner, p.pending, secure, &p), XERR_TYPE) ||
            !xl6ForeignTcpVisitV1(p.owner, duringVisit, &p) || p.calls) return false;
    }
    bool moved = xl6ForeignTcpHandoffV1(p.owner, p.pending, tcp, &p);
    if (mode == 1) return moved && p.calls == 1;
    if (mode == 2) return expectFailure(moved, XERR_STATE) && p.calls == 0;
    return expectFailure(moved, XERR_PROTOCOL) && p.calls == 1;
}

bool tryTlsMove(xvalue* stream, xvalue* buffer, int mode)
{
    Probe p = {handle(stream), handle(buffer), 0, mode == 1};
    if (mode == 0 && !expectFailure(xl6ForeignTcpHandoffV1(p.owner, p.pending, tcp, &p), XERR_TYPE))
        return false;
    bool moved = xl6ForeignTlsHandoffV1(p.owner, p.pending, secure, &p);
    if (mode == 1) return moved && p.calls == 1;
    if (mode == 2) return expectFailure(moved, XERR_STATE) && p.calls == 0;
    return expectFailure(moved, XERR_PROTOCOL) && p.calls == 1;
}
