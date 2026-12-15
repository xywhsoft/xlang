#include "xlang_xtp_reader.h"

void xl6XtpReaderConfigInit(XL6XtpReaderConfig* output)
{
    xtpreaderconfig c;
    xtpReaderConfigInit(&c);
    *output = (XL6XtpReaderConfig){c.Codec, c.Mode, c.RetainBytes, c.MaxStorageBytes, c.MaxWorkBytes,
        c.MaxFrames, c.MaxConsecutiveBad, c.MaxBad, c.ReceiveTimeoutUs};
}

static bool allowClose(void* raw)
{
    const XL6XtpReader* reader = raw;
    if (!reader->Dispatching) return true;
    xrtSetErrorInfo(XERR_STATE, "xtp.reader", XTP_E_STATE, "cannot close an active XTP reader");
    return false;
}

static bool traceReader(const void* raw, XL6_ModuleOwnershipVisit visit, void* data)
{
    const XL6XtpReader* reader = raw;
    return visit(reader->Owner.reference, data);
}

static bool destroyReader(void* raw)
{
    XL6XtpReader* reader = raw;
    if (!reader) return true;
    if (xtpReaderDestroy(reader->Native) != XTP_OK) return false;
    (void)reader->Owner.Drop(reader->Owner.reference.Data);
    xrtFree(reader);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XtpReaderPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xtp.reader", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyReader, .TraceRaw = traceReader, .RequestClose = allowClose
};

void xl6XtpReaderRollback(XL6XtpReader* reader)
{
    /* An unadopted reader cannot have entered input or drive. */
    (void)destroyReader(reader);
}

int xl6XtpReaderCreate(const XL6XtpReaderConfig* c, const XL6XtpReaderEvents* hooks,
    const XL6XtpReaderOwner* owner, XL6XtpReader** output)
{
    const xtpreaderconfig config = {c->Codec, (xtpinputmode)c->Mode, c->RetainBytes, c->MaxStorageBytes,
        c->MaxWorkBytes, c->MaxFrames, c->MaxConsecutiveBad, c->MaxBad, c->ReceiveTimeoutUs, NULL, NULL};
    const xtpreaderevents events = {hooks->Frame, hooks->Drop};
    xtpreader* native = NULL;
    xtpresult code = xtpReaderCreate(&config, &events, hooks->Data, &native);
    if (code != XTP_OK) {
        xrtSetErrorInfo(code == XTP_E_MEMORY ? XERR_MEMORY : XERR_ARGUMENT,
            "xtp.reader", code, "XTP reader creation failed");
        return code;
    }
    XL6XtpReader* reader = xrtMalloc(sizeof(*reader));
    if (!reader || !owner->Hold(owner->reference.Data)) {
        xtpReaderDestroy(native);
        xrtFree(reader);
        return XTP_E_MEMORY;
    }
    *reader = (XL6XtpReader){.Native = native, .Owner = *owner};
    *output = reader;
    return XTP_OK;
}
