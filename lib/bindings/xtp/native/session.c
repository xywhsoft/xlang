#include "xlang_xtp_session.h"

void xl6XtpConfigInit(XL6XtpConfig* output)
{
    xtpconfig c;
    xtpConfigInit(&c);
    *output = (XL6XtpConfig){xl6XtpReaderOptions(c.Reader), c.MaxPending, c.MaxIncomingRequests,
        c.MaxLanes, c.MaxTxFrames, c.MaxTxBytes, c.BatchBytes, c.ResponseReserveBytes,
        c.ResponseReserveFrames, c.MaxResponseBytes, c.MaxSessionBytes, c.DedupWindow,
        c.DefaultOperationTimeoutUs, c.IncomingRequestTimeoutUs, c.Delivery};
}

static bool traceSession(const void* raw, XL6_ModuleOwnershipVisit visit, void* data)
{
    const XL6XtpSession* session = raw;
    return visit(session->Owner.reference, data);
}

static bool destroySession(void* raw)
{
    XL6XtpSession* session = raw;
    if (!session) return true;
    /* Explicit release requires CLOSED. An abandoned root still owns a live
     * native session. Close at the maximum monotonic time to drain bounded
     * completion batches before dropping the callback group. No more submits
     * can succeed after the close request. */
    xtpresult code;
    do {
        code = xtpClose(session->Native, UINT64_MAX);
    } while (code == XTP_AGAIN);
    if (code != XTP_CLOSED || xtpDestroy(session->Native) != XTP_OK) return false;
    (void)session->Owner.Drop(session->Owner.reference.Data);
    xrtFree(session);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XtpSessionPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xtp.session", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroySession, .TraceRaw = traceSession
};

void xl6XtpSessionRollback(XL6XtpSession* session)
{
    (void)destroySession(session);
}

int xl6XtpSessionCreate(const XL6XtpConfig* c, const XL6XtpEvents* hooks,
    const XL6XtpReaderOwner* owner, XL6XtpSession** output)
{
    const xtpconfig config = {xl6XtpReaderNativeOptions(&c->Reader), c->MaxPending, c->MaxIncomingRequests,
        c->MaxLanes, c->MaxTxFrames, c->MaxTxBytes, c->BatchBytes, c->ResponseReserveBytes,
        c->ResponseReserveFrames, c->MaxResponseBytes, c->MaxSessionBytes, c->DedupWindow,
        c->DefaultOperationTimeoutUs, c->IncomingRequestTimeoutUs, c->Delivery, NULL, NULL};
    const xtpevents events = {hooks->OnMessage, hooks->OnComplete, hooks->OnFault};
    xtpsession* native = NULL;
    xtpresult code = xtpCreate(&config, &events, hooks->Data, &native);
    if (code != XTP_OK) {
        if (!xrtGetError())
            xrtSetErrorInfo(code == XTP_E_MEMORY ? XERR_MEMORY : code == XTP_E_ARGUMENT ? XERR_ARGUMENT : XERR_STATE,
                "xtp.session", code, "XTP session creation failed");
        return code;
    }
    XL6XtpSession* session = xrtMalloc(sizeof(*session));
    if (!session || !owner->Hold(owner->reference.Data)) {
        xtpClose(native, 0);
        xtpDestroy(native);
        xrtFree(session);
        return XTP_E_MEMORY;
    }
    *session = (XL6XtpSession){.Native = native, .Owner = *owner};
    *output = session;
    return XTP_OK;
}

int xl6XtpSessionViewBatch(xtpsession* s, uint64_t nowUs, const XL6XtpItem* items,
    size_t count, XL6XtpOperations* operations)
{
    /* Let XTP validate state before reporting an invalid count. No partial submissions. */
    if (!count || count > XTP_BATCH_MAX)
        return xtpSubmitBatch(s, NULL, count, NULL, nowUs, NULL);
    xtpmessage messages[XTP_BATCH_MAX];
    xtpsubmitoptions options[XTP_BATCH_MAX];
    for (size_t i = 0; i < count; ++i) {
        const XL6XtpOptions* o = &items[i].Options;
        messages[i] = xl6XtpNativeMessage(&items[i].Message, items[i].Name, items[i].Body);
        options[i] = (xtpsubmitoptions){o->DeadlineUs, o->LaneID, o->Replay, NULL};
    }
    int rc = xtpSubmitBatch(s, messages, count, options, nowUs, operations->Entries);
    if (rc == XTP_OK) operations->Count = count;
    return rc;
}

int xl6XtpSessionViewBatchParams(xtpsession* s, uint64_t nowUs, const XL6XtpItemParams* items, size_t count,
    const xbytesview* values, size_t valueCount, const xtpfield* fields, size_t fieldCount, XL6XtpOperations* operations)
{
    if (!count || count > XTP_BATCH_MAX)
        return xtpSubmitBatch(s, NULL, count, NULL, nowUs, NULL);
    xtpmessage messages[XTP_BATCH_MAX];
    xtpsubmitoptions options[XTP_BATCH_MAX];
    for (size_t i = 0; i < count; ++i) {
        const XL6XtpItem* item = &items[i].Item;
        const XL6XtpOptions* o = &item->Options;
        messages[i] = xl6XtpNativeMessage(&item->Message, item->Name, item->Body);
        if (!xl6XtpBatchRange(&items[i].Params, values, valueCount, fields, fieldCount, &messages[i].Params))
            return XTP_E_ARGUMENT;
        options[i] = (xtpsubmitoptions){o->DeadlineUs, o->LaneID, o->Replay, NULL};
    }
    int rc = xtpSubmitBatch(s, messages, count, options, nowUs, operations->Entries);
    if (rc == XTP_OK) operations->Count = count;
    return rc;
}
