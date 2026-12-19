#include "xlang_xmail_message.h"

static bool destroyWriteReport(void* raw)
{
    xrtFree(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6MailWriteReportPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xmail.write.report",
    .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyWriteReport,
    .DestroyUnadopted = destroyWriteReport
};

/* The native view borrows all three slices of the same immutable input. */
typedef struct MailMessageOwner {
    xmailmessageview View;
    xvalue* Input;
} MailMessageOwner;

int xl6MailMessageParse(xvalue* source, size_t maxHeaderBytes, size_t maxHeaders, xmailmessageview** output)
{
    xbytesview bytesView;
    xmailmessageview view;
    *output = NULL;
    if (!xrtValueGetBytes(source, &bytesView) ||
        !xrtMailMessageParse(xl6MailAsText(bytesView), maxHeaderBytes, maxHeaders, &view)) return -1;
    MailMessageOwner* owner = xrtMalloc(sizeof(*owner));
    if (!owner) return -1;
    owner->Input = xrtValueRetain(source);
    if (!owner->Input) {
        xrtFree(owner);
        return -1;
    }
    owner->View = view;
    *output = &owner->View;
    return 0;
}

void xl6MailMessageDrop(xmailmessageview* message)
{
    MailMessageOwner* owner = (MailMessageOwner*)message;
    if (!owner) return;
    xrtValueRelease(owner->Input);
    xrtFree(owner);
}

static bool destroyMessage(void* raw)
{
    xl6MailMessageDrop(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6MailMessagePolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xmail.message",
    .watchAlignment = 1,
    .callAlignment = 1,
    .Destroy = destroyMessage
};

static int openHeaderCursor(xvalue* source, xstrview input, XL6MailHeaderCursor** output)
{
    *output = NULL;
    xmailheadercursor cursor;
    if (!xrtMailHeaderCursorInit(&cursor, input)) return -1;
    XL6MailHeaderCursor* owner = xrtMalloc(sizeof(*owner));
    if (!owner) return -1;
    owner->Input = xrtValueRetain(source);
    if (!owner->Input) {
        xrtFree(owner);
        return -1;
    }
    owner->Cursor = cursor;
    owner->Current = (xmailheaderview){0};
    *output = owner;
    return 0;
}

int xl6MailHeaderCursorInit(xvalue* source, XL6MailHeaderCursor** output)
{
    *output = NULL;
    xbytesview data;
    if (!xrtValueGetBytes(source, &data)) return -1;
    return openHeaderCursor(source, xl6MailAsText(data), output);
}

int xl6MailHeaderFromMessage(const xmailmessageview* message, XL6MailHeaderCursor** output)
{
    return openHeaderCursor(((const MailMessageOwner*)message)->Input, message->Headers, output);
}

void xl6MailHeaderDrop(XL6MailHeaderCursor* owner)
{
    if (!owner) return;
    xrtValueRelease(owner->Input);
    xrtFree(owner);
}

static bool destroyHeaderCursor(void* raw)
{
    xl6MailHeaderDrop(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6MailHeaderPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xmail.header-cursor",
    .watchAlignment = 1,
    .callAlignment = 1,
    .Destroy = destroyHeaderCursor
};

int xl6MailAddressCursorInit(xvalue* source, uint32 flags, XL6MailAddressCursor** output)
{
    *output = NULL;
    xbytesview data;
    if (!xrtValueGetBytes(source, &data)) return -1;
    xstrview input = xl6MailAsText(data);
    xmailaddresscursor cursor;
    if (!xrtMailAddressCursorInit(&cursor, input, flags)) return -1;
    XL6MailAddressCursor* owner = xrtMalloc(sizeof(*owner));
    if (!owner) return -1;
    owner->Input = xrtValueRetain(source);
    if (!owner->Input) {
        xrtFree(owner);
        return -1;
    }
    owner->Cursor = cursor;
    owner->Current = (xmailaddressview){0};
    *output = owner;
    return 0;
}

void xl6MailAddressDrop(XL6MailAddressCursor* owner)
{
    if (!owner) return;
    xrtValueRelease(owner->Input);
    xrtFree(owner);
}

static bool destroyAddressCursor(void* raw)
{
    xl6MailAddressDrop(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6MailAddressPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xmail.address-cursor",
    .watchAlignment = 1,
    .callAlignment = 1,
    .Destroy = destroyAddressCursor
};

/* XRT allocates the decoded bytes but borrows two tags from the input.
 * Adopt the exact result allocation. Pin the input only when needed. */
typedef struct MailParamOwner {
    xmailparaminfo Info;
    xvalue* Input;
    xvalue* Data;
} MailParamOwner;

int xl6MailParamFind(xvalue* source, xstrview name, xmailparaminfo** output)
{
    *output = NULL;
    xbytesview parameters;
    if (!xrtValueGetBytes(source, &parameters)) return -1;
    xmailparaminfo info;
    size_t size;
    bytes data = (bytes)xrtMailParamFind(xl6MailAsText(parameters), name, &size, &info);
    if (!data) return xrtGetError() ? -1 : 0;
    MailParamOwner* owner = xrtMalloc(sizeof(*owner));
    if (owner) {
        owner->Info = info;
        owner->Input = NULL;
        if (info.Charset.Data || info.Language.Data) {
            owner->Input = xrtValueRetain(source);
            if (!owner->Input) goto failed;
        }
        owner->Data = xrtValueBytesTake(&data, size);
        if (!owner->Data) goto failed;
        *output = &owner->Info;
        return 0;
    }
failed:
    {
        xerror* primary = xrtTakeError();
        if (owner && owner->Input) xrtValueRelease(owner->Input);
        xrtFree(owner);
        xrtFree(data);
        if (primary) xrtSetErrorTake(primary);
        return -1;
    }
}

xvalue* xl6MailParamData(const xmailparaminfo* info)
{
    const MailParamOwner* owner = (const MailParamOwner*)info;
    return xrtValueRetain(owner->Data);
}

void xl6MailParamInfoDrop(xmailparaminfo* info)
{
    MailParamOwner* owner = (MailParamOwner*)info;
    if (!owner) return;
    if (owner->Input) xrtValueRelease(owner->Input);
    xrtValueRelease(owner->Data);
    xrtFree(owner);
}

static bool destroyParamInfo(void* raw)
{
    xl6MailParamInfoDrop(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6MailParamInfoPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xmail.param",
    .watchAlignment = 1,
    .callAlignment = 1,
    .Destroy = destroyParamInfo
};

int xl6MailParamCursorInit(xvalue* source, XL6MailParamCursor** output)
{
    *output = NULL;
    xbytesview data;
    if (!xrtValueGetBytes(source, &data)) return -1;
    xstrview input = xl6MailAsText(data);
    xmailparamcursor cursor;
    if (!xrtMailParamCursorInit(&cursor, input)) return -1;
    XL6MailParamCursor* owner = xrtMalloc(sizeof(*owner));
    if (!owner) return -1;
    owner->Input = xrtValueRetain(source);
    if (!owner->Input) {
        xrtFree(owner);
        return -1;
    }
    owner->Cursor = cursor;
    owner->Current = (xmailparamview){0};
    *output = owner;
    return 0;
}

void xl6MailParamDrop(XL6MailParamCursor* owner)
{
    if (!owner) return;
    xrtValueRelease(owner->Input);
    xrtFree(owner);
}

static bool destroyParamCursor(void* raw)
{
    xl6MailParamDrop(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6MailParamPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xmail.param-cursor",
    .watchAlignment = 1,
    .callAlignment = 1,
    .Destroy = destroyParamCursor
};

static int openMultipartCursor(xvalue* source, xstrview input, xvalue* boundary, size_t maxParts, XL6MailMultipartCursor** output)
{
    *output = NULL;
    xbytesview delimiter;
    if (!xrtValueGetBytes(boundary, &delimiter)) return -1;
    xmailmultipartcursor cursor;
    if (!xrtMailMultipartCursorInit(&cursor, input, xl6MailAsText(delimiter), maxParts)) return -1;
    XL6MailMultipartCursor* owner = xrtMalloc(sizeof(*owner));
    if (!owner) return -1;
    owner->Input = xrtValueRetain(source);
    if (!owner->Input) {
        xrtFree(owner);
        return -1;
    }
    owner->Boundary = xrtValueRetain(boundary);
    if (!owner->Boundary) {
        xerror* failure = xrtTakeError();
        xrtValueRelease(owner->Input);
        xrtFree(owner);
        xrtSetErrorTake(failure);
        return -1;
    }
    owner->Cursor = cursor;
    owner->Current = (xmailmultipartview){0};
    *output = owner;
    return 0;
}

int xl6MailMultipartCursorInit(xvalue* source, xvalue* boundary, size_t maxParts, XL6MailMultipartCursor** output)
{
    *output = NULL;
    xbytesview data;
    if (!xrtValueGetBytes(source, &data)) return -1;
    return openMultipartCursor(source, xl6MailAsText(data), boundary, maxParts, output);
}

int xl6MailMultipartFromMessage(const xmailmessageview* message, xvalue* boundary, size_t maxParts, XL6MailMultipartCursor** output)
{
    return openMultipartCursor(((const MailMessageOwner*)message)->Input, message->Body, boundary, maxParts, output);
}

void xl6MailMultipartDrop(XL6MailMultipartCursor* owner)
{
    if (!owner) return;
    xrtValueRelease(owner->Boundary);
    xrtValueRelease(owner->Input);
    xrtFree(owner);
}

static bool destroyMultipartCursor(void* raw)
{
    xl6MailMultipartDrop(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6MailMultipartPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xmail.multipart-cursor",
    .watchAlignment = 1,
    .callAlignment = 1,
    .Destroy = destroyMultipartCursor
};
