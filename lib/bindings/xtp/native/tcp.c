#include "xlang_xtp_session.h"
#include <xl_foreign_net.h>

typedef struct {
    const xtpoutput* Output;
    size_t* Accepted;
    int Result;
} TcpWrite;

static bool writeTcp(struct xnetstream* stream, void* data)
{
    TcpWrite* call = data;
    call->Result = xtpTcpWrite(stream, call->Output, call->Accepted);
    return true;
}

int xl6XtpWriteTcp(const xtpoutput* output, xvalue* transport, size_t* accepted)
{
    TcpWrite call = {output, accepted, XTP_E_STATE};
    const xvalue* owner = xrtValueObjectGet(transport, XRT_STR_LITERAL("handle"));
    if (!xl6ForeignTcpVisitV1(owner, writeTcp, &call)) return XTP_E_STATE;
    return call.Result;
}

typedef struct {
    XL6XtpSession* Session;
    unsigned int Lane;
    const xtpwritebudget* Budget;
    uint64_t NowUs;
    xtpwriteprogress* Progress;
    int Result;
} TcpDrain;

/* A single pin spans the synchronous drain. Neither the session nor a
 * callback may keep the stream after the visitor has returned. */
static bool drainTcp(struct xnetstream* stream, void* data)
{
    TcpDrain* call = data;
    call->Result = xl6XtpSessionDrain(call->Session, call->Lane, xtpTcpWrite, stream,
        call->Budget, call->NowUs, call->Progress);
    return true;
}

int xl6XtpDrainTcp(XL6XtpSession* session, unsigned int lane, xvalue* transport,
    const xtpwritebudget* budget, uint64_t nowUs, xtpwriteprogress* progress)
{
    *progress = (xtpwriteprogress){0};
    TcpDrain call = {session, lane, budget, nowUs, progress, XTP_E_STATE};
    const xvalue* owner = xrtValueObjectGet(transport, XRT_STR_LITERAL("handle"));
    if (!xl6ForeignTcpVisitV1(owner, drainTcp, &call)) return XTP_E_STATE;
    return call.Result;
}
