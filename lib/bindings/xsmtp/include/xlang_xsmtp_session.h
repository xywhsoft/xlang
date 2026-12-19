#ifndef XLANG_XSMTP_SESSION_H
#define XLANG_XSMTP_SESSION_H

#include "xlang_xsmtp.h"
#include "xlang_xmail_net.h"
#include <__xl_runtime/xl6_foreign_view.h>
#include <__xl_runtime/xl6_native_handle.h>

typedef struct XL6SmtpSession {
    xsmtpclient* Client;
    xvalue* Engine;
} XL6SmtpSession;

typedef struct XL6SmtpConfig {
    XL6MailNetConfig Net;
    uint16 Port;
    size_t ReplyLines;
    bool HeloFallback;
} XL6SmtpConfig;

typedef struct XL6SmtpAuth {
    xsmtpauthmethod Method;
    bool InitialResponse, AllowPlaintext;
} XL6SmtpAuth;

typedef struct XL6SmtpReply {
    int Code;
    size_t Lines, Size;
    uint8 Text[];
} XL6SmtpReply;

extern const XL6_ForeignViewDescriptorV1 xl6SmtpClientPolicy, xl6SmtpReplyPolicy;
int xl6SmtpConfigInit(XL6SmtpConfig*);
bool xl6SmtpConfigValid(xvalue*, xvalue*, xstrview, const XL6SmtpConfig*, xstrview, xvalue*);
int xl6SmtpAuthConfigInit(XL6SmtpAuth*);
bool xl6SmtpAuthConfigValid(const XL6SmtpAuth*, xstrview, xstrview, xstrview);
int xl6SmtpOpen(xvalue*, xvalue*, xstrview, const XL6SmtpConfig*, xstrview, int64, xvalue*, xvalue*, XL6SmtpSession**);
void xl6SmtpDestroy(XL6SmtpSession*);
void xl6SmtpDropReply(XL6SmtpReply*);
int xl6SmtpLastReply(XL6SmtpSession*, XL6SmtpReply**);
int xl6SmtpReceive(XL6SmtpSession*, int64, xvalue*, XL6SmtpReply**);
int xl6SmtpCommandReply(XL6SmtpSession*, xstrview, xstrview, int64, xvalue*, XL6SmtpReply**);
bool xl6SmtpAuth(XL6SmtpSession*, const XL6SmtpAuth*, xstrview, xstrview, xstrview, int64, xvalue*);

static inline xbytesview xl6SmtpReplyText(const XL6SmtpReply* reply)
{
    return (xbytesview){reply->Text, reply->Size};
}

/* Keep the typed token alive for the entire blocking call. */
static inline bool xl6SmtpBorrow(xvalue* cancel, XL6_NativeHandleAccessV1* access)
{
    if (!cancel || xrtValueType(cancel) == XVALUE_NULL) return true;
    return xl6NativeHandleAccessBeginV1(xrtValueObjectGet(cancel, XRT_STR_LITERAL("handle")),
        xl6CancellationTokenHandlePolicyV1Get(), XL6_NATIVE_HANDLE_ACCESS_CALL_V1, access);
}

static inline bool xl6SmtpFinish(XL6_NativeHandleAccessV1* access, bool ok)
{
    if (!access->self) return ok;
    xerror* error = ok ? NULL : xrtTakeError();
    bool ended = xl6NativeHandleAccessEndV1(access);
    if (error) xrtSetErrorTake(error);
    return ok && ended;
}

static inline bool xl6SmtpSend(XL6SmtpSession* session, xstrview line, int64 timeout, xvalue* cancel)
{
    XL6_NativeHandleAccessV1 access = {0};
    return xl6SmtpBorrow(cancel, &access) &&
        xl6SmtpFinish(&access, xrtSmtpClientSend(session->Client, line, timeout, access.raw));
}

static inline bool xl6SmtpAuthLine(XL6SmtpSession* session, xstrview line, int64 timeout, xvalue* cancel)
{
    XL6_NativeHandleAccessV1 access = {0};
    return xl6SmtpBorrow(cancel, &access) &&
        xl6SmtpFinish(&access, xrtSmtpClientAuthLine(session->Client, line, timeout, access.raw));
}

static inline bool xl6SmtpNoop(XL6SmtpSession* session, int64 timeout, xvalue* cancel)
{
    XL6_NativeHandleAccessV1 access = {0};
    return xl6SmtpBorrow(cancel, &access) &&
        xl6SmtpFinish(&access, xrtSmtpClientNoop(session->Client, timeout, access.raw));
}

static inline bool xl6SmtpQuit(XL6SmtpSession* session, int64 timeout, xvalue* cancel)
{
    XL6_NativeHandleAccessV1 access = {0};
    return xl6SmtpBorrow(cancel, &access) &&
        xl6SmtpFinish(&access, xrtSmtpClientQuit(session->Client, timeout, access.raw));
}

static inline uint64 xl6SmtpSizeLimit(XL6SmtpSession* session)
{
    return xrtSmtpClientSizeLimit(session->Client);
}

static inline uint64 xl6SmtpCapabilities(XL6SmtpSession* session)
{
    return xrtSmtpClientCapabilities(session->Client);
}

static inline bool xl6SmtpAbort(XL6SmtpSession* session) { return xrtSmtpClientAbort(session->Client); }

static inline unsigned int xl6SmtpState(XL6SmtpSession* session) { return xrtSmtpClientState(session->Client); }

static inline unsigned int xl6SmtpSecurity(XL6SmtpSession* session) { return xrtSmtpClientSecurity(session->Client); }

static inline bool xl6SmtpAuthenticated(XL6SmtpSession* session) { return xrtSmtpClientAuthenticated(session->Client); }

static inline bool xl6SmtpMail(XL6SmtpSession* session, xstrview path, xstrview parameters, int64 timeout, xvalue* cancel)
{
    XL6_NativeHandleAccessV1 access = {0};
    return xl6SmtpBorrow(cancel, &access) &&
        xl6SmtpFinish(&access, xrtSmtpClientMail(session->Client, path, parameters, timeout, access.raw));
}

static inline bool xl6SmtpRcpt(XL6SmtpSession* session, xstrview path, xstrview parameters, int64 timeout, xvalue* cancel)
{
    XL6_NativeHandleAccessV1 access = {0};
    return xl6SmtpBorrow(cancel, &access) &&
        xl6SmtpFinish(&access, xrtSmtpClientRcpt(session->Client, path, parameters, timeout, access.raw));
}

static inline bool xl6SmtpDataBegin(XL6SmtpSession* session, int64 timeout, xvalue* cancel)
{
    XL6_NativeHandleAccessV1 access = {0};
    return xl6SmtpBorrow(cancel, &access) &&
        xl6SmtpFinish(&access, xrtSmtpClientDataBegin(session->Client, timeout, access.raw));
}

static inline bool xl6SmtpDataWrite(XL6SmtpSession* session, xbytesview data, int64 timeout, xvalue* cancel)
{
    XL6_NativeHandleAccessV1 access = {0};
    return xl6SmtpBorrow(cancel, &access) &&
        xl6SmtpFinish(&access, xrtSmtpClientDataWrite(session->Client, data, timeout, access.raw));
}

static inline bool xl6SmtpDataEnd(XL6SmtpSession* session, int64 timeout, xvalue* cancel)
{
    XL6_NativeHandleAccessV1 access = {0};
    return xl6SmtpBorrow(cancel, &access) &&
        xl6SmtpFinish(&access, xrtSmtpClientDataEnd(session->Client, timeout, access.raw));
}

static inline bool xl6SmtpData(XL6SmtpSession* session, xstrview message, int64 timeout, xvalue* cancel)
{
    XL6_NativeHandleAccessV1 access = {0};
    return xl6SmtpBorrow(cancel, &access) &&
        xl6SmtpFinish(&access, xrtSmtpClientData(session->Client, message, timeout, access.raw));
}

static inline bool xl6SmtpBdatBegin(XL6SmtpSession* session, size_t size, bool last, int64 timeout, xvalue* cancel)
{
    XL6_NativeHandleAccessV1 access = {0};
    return xl6SmtpBorrow(cancel, &access) &&
        xl6SmtpFinish(&access, xrtSmtpClientBdatBegin(session->Client, size, last, timeout, access.raw));
}

static inline bool xl6SmtpBdatWrite(XL6SmtpSession* session, xbytesview data, int64 timeout, xvalue* cancel)
{
    XL6_NativeHandleAccessV1 access = {0};
    return xl6SmtpBorrow(cancel, &access) &&
        xl6SmtpFinish(&access, xrtSmtpClientBdatWrite(session->Client, data, timeout, access.raw));
}

static inline bool xl6SmtpBdatEnd(XL6SmtpSession* session, int64 timeout, xvalue* cancel)
{
    XL6_NativeHandleAccessV1 access = {0};
    return xl6SmtpBorrow(cancel, &access) &&
        xl6SmtpFinish(&access, xrtSmtpClientBdatEnd(session->Client, timeout, access.raw));
}

static inline bool xl6SmtpBdat(XL6SmtpSession* session, xbytesview data, bool last, int64 timeout, xvalue* cancel)
{
    XL6_NativeHandleAccessV1 access = {0};
    return xl6SmtpBorrow(cancel, &access) &&
        xl6SmtpFinish(&access, xrtSmtpClientBdat(session->Client, data, last, timeout, access.raw));
}

static inline bool xl6SmtpReset(XL6SmtpSession* session, int64 timeout, xvalue* cancel)
{
    XL6_NativeHandleAccessV1 access = {0};
    return xl6SmtpBorrow(cancel, &access) &&
        xl6SmtpFinish(&access, xrtSmtpClientReset(session->Client, timeout, access.raw));
}

static inline bool xl6SmtpClose(XL6SmtpSession* session, int64 timeout)
{
    return xrtSmtpClientClose(session->Client, timeout);
}

static inline bool xl6SmtpSubmit(const xmailmessage* message, XL6SmtpSession* session, int64 timeout, xvalue* cancel)
{
    XL6_NativeHandleAccessV1 access = {0};
    return xl6SmtpBorrow(cancel, &access) &&
        xl6SmtpFinish(&access, xrtSmtpSubmit(session->Client, message, timeout, access.raw));
}

static inline bool xl6SmtpSubmitEnvelope(const xmailmessage* message, XL6SmtpSession* session,
    const xsmtpenvelope* envelope, int64 timeout, xvalue* cancel)
{
    XL6_NativeHandleAccessV1 access = {0};
    return xl6SmtpBorrow(cancel, &access) &&
        xl6SmtpFinish(&access, xrtSmtpSubmitEnvelope(session->Client, envelope, message, timeout, access.raw));
}

/* Omitted strings must not allocate a boxed empty string for each command. */
static inline bool xl6SmtpShortAuthConfigValid(const XL6SmtpAuth* options, xstrview user, xstrview secret)
{
    return xl6SmtpAuthConfigValid(options, user, secret, (xstrview)XRT_STR_LITERAL(""));
}

static inline bool xl6SmtpShortAuth(XL6SmtpSession* session, const XL6SmtpAuth* options,
    xstrview user, xstrview secret, int64 timeout)
{
    return xl6SmtpAuth(session, options, user, secret, (xstrview)XRT_STR_LITERAL(""), timeout, NULL);
}

static inline bool xl6SmtpShortMail(XL6SmtpSession* session, xstrview path, int64 timeout)
{
    return xl6SmtpMail(session, path, (xstrview)XRT_STR_LITERAL(""), timeout, NULL);
}

static inline bool xl6SmtpShortRcpt(XL6SmtpSession* session, xstrview path, int64 timeout)
{
    return xl6SmtpRcpt(session, path, (xstrview)XRT_STR_LITERAL(""), timeout, NULL);
}

static inline int xl6SmtpShortCommandReply(XL6SmtpSession* session, xstrview verb, int64 timeout, XL6SmtpReply** out)
{
    return xl6SmtpCommandReply(session, verb, (xstrview)XRT_STR_LITERAL(""), timeout, NULL, out);
}

#define xl6SmtpSubmitDefault xl6SmtpSubmit
#define xl6SmtpSubmitEnvelopeDefault xl6SmtpSubmitEnvelope

/* Omitted managed arguments are explicit NULL slots in the same C call. */
#define xl6SmtpConfigValidDefault xl6SmtpConfigValid
#define xl6SmtpOpenDefault xl6SmtpOpen
#define xl6SmtpOpenCancel xl6SmtpOpen
#define xl6SmtpOpenTls xl6SmtpOpen
#define xl6SmtpSendDefault xl6SmtpSend
#define xl6SmtpAuthLineDefault xl6SmtpAuthLine
#define xl6SmtpReceiveDefault xl6SmtpReceive
#define xl6SmtpCommandReplyDefault xl6SmtpCommandReply
#define xl6SmtpAuthDefault xl6SmtpAuth
#define xl6SmtpMailDefault xl6SmtpMail
#define xl6SmtpRcptDefault xl6SmtpRcpt
#define xl6SmtpDataBeginDefault xl6SmtpDataBegin
#define xl6SmtpDataWriteDefault xl6SmtpDataWrite
#define xl6SmtpDataEndDefault xl6SmtpDataEnd
#define xl6SmtpDataDefault xl6SmtpData
#define xl6SmtpBdatBeginDefault xl6SmtpBdatBegin
#define xl6SmtpBdatWriteDefault xl6SmtpBdatWrite
#define xl6SmtpBdatEndDefault xl6SmtpBdatEnd
#define xl6SmtpBdatDefault xl6SmtpBdat
#define xl6SmtpResetDefault xl6SmtpReset
#define xl6SmtpNoopDefault xl6SmtpNoop
#define xl6SmtpQuitDefault xl6SmtpQuit

#endif
