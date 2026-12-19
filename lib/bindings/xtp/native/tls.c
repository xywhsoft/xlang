#include "xlang_xtp_session.h"
#include <__xl_runtime/xl6_foreign_resource.h>

typedef struct {
    const xtpoutput* Output;
    size_t* Accepted;
    int Result;
} TlsWrite;

static bool writeTls(struct xtlsstream* stream, void* data)
{
    TlsWrite* call = data;
    call->Result = xtpTlsWrite(stream, call->Output, call->Accepted);
    return true;
}

int xl6XtpWriteTls(const xtpoutput* output, xvalue* transport, size_t* accepted)
{
    /* Match xtpTlsWrite's lane preconditions before crossing threads.
     * A record or an unreliable chunk never enters the TLS transport. */
    if (!output || !accepted || output->Mode != XTP_INPUT_STREAM || !output->Reliable)
        return XTP_E_ARGUMENT;
    TlsWrite call = {output, accepted, XTP_E_STATE};
    xvalue* owner = xrtValueObjectGet(transport, XRT_STR_LITERAL("handle"));
    if (!xl6ForeignTlsStreamVisitV1(owner, writeTls, &call)) return XTP_E_STATE;
    return call.Result;
}

/* Keep session state and application callbacks on the caller's thread.
 * Only the native TLS operation sees the borrowed stream on its worker. */
static xtpresult writeChunk(void* transport, const xtpoutput* output, size_t* accepted)
{
    return xl6XtpWriteTls(output, transport, accepted);
}

int xl6XtpDrainTls(XL6XtpSession* session, unsigned int lane, xvalue* transport,
    const xtpwritebudget* budget, uint64_t nowUs, xtpwriteprogress* progress)
{
    return xl6XtpSessionDrain(session, lane, writeChunk, transport, budget, nowUs, progress);
}
