#ifndef XLANG_XPOP3_SESSION_H
#define XLANG_XPOP3_SESSION_H

#include "xlang_xpop3.h"
#include "xlang_xmail_net.h"
#include "xlang_xmail_tree.h"
#include "xlang_xmail_stream.h"
#include <__xl_runtime/xl6_foreign_view.h>
#include <__xl_runtime/xl6_native_handle.h>

typedef struct XL6Pop3Session {
    xpop3client* Client;
    xvalue* Engine;
} XL6Pop3Session;

typedef struct XL6Pop3Config {
    XL6MailNetConfig Net;
    uint16 Port;
    bool ReadCapabilities;
} XL6Pop3Config;

typedef struct XL6Pop3Auth {
    xpop3authmethod Method;
    bool InitialResponse, AllowPlaintext;
} XL6Pop3Auth;

typedef struct XL6Pop3Response {
    bool Ok;
    size_t Size, TextSize;
    uint8 Source[];
} XL6Pop3Response;

extern const XL6_ForeignViewDescriptorV1 xl6Pop3ClientPolicy, xl6Pop3ReplyPolicy;
int xl6Pop3ConfigInit(XL6Pop3Config*);
bool xl6Pop3ConfigValid(xvalue*, xvalue*, xstrview, const XL6Pop3Config*, xvalue*);
int xl6Pop3AuthConfigInit(XL6Pop3Auth*);
bool xl6Pop3AuthConfigValid(const XL6Pop3Auth*, xstrview, xstrview, xstrview);
int xl6Pop3Open(xvalue*, xvalue*, xstrview, const XL6Pop3Config*, int64, xvalue*, xvalue*, XL6Pop3Session**);
void xl6Pop3Destroy(XL6Pop3Session*);
void xl6Pop3DropReply(XL6Pop3Response*);
int xl6Pop3LastReply(XL6Pop3Session*, XL6Pop3Response**);
int xl6Pop3Receive(XL6Pop3Session*, int64, xvalue*, XL6Pop3Response**);
int xl6Pop3CommandReply(XL6Pop3Session*, xstrview, xstrview, int64, xvalue*, XL6Pop3Response**);
bool xl6Pop3Auth(XL6Pop3Session*, const XL6Pop3Auth*, xstrview, xstrview, xstrview, int64, xvalue*);

static inline xbytesview xl6Pop3ReplyText(const XL6Pop3Response* reply)
{
    return (xbytesview){reply->Source + reply->Size - reply->TextSize, reply->TextSize};
}

static inline xbytesview xl6Pop3ReplySource(const XL6Pop3Response* reply)
{
    return (xbytesview){reply->Source, reply->Size};
}

/* Keep the typed token alive for the entire blocking call. */
static inline bool xl6Pop3Borrow(xvalue* cancel, XL6_NativeHandleAccessV1* access)
{
    if (!cancel || xrtValueType(cancel) == XVALUE_NULL) return true;
    return xl6NativeHandleAccessBeginV1(xrtValueObjectGet(cancel, XRT_STR_LITERAL("handle")),
        xl6CancellationTokenHandlePolicyV1Get(), XL6_NATIVE_HANDLE_ACCESS_CALL_V1, access);
}

static inline bool xl6Pop3Finish(XL6_NativeHandleAccessV1* access, bool ok)
{
    if (!access->self) return ok;
    xerror* error = ok ? NULL : xrtTakeError();
    bool ended = xl6NativeHandleAccessEndV1(access);
    if (error) xrtSetErrorTake(error);
    return ok && ended;
}

static inline bool xl6Pop3Send(XL6Pop3Session* session, xstrview line, int64 timeout, xvalue* cancel)
{
    XL6_NativeHandleAccessV1 access = {0};
    return xl6Pop3Borrow(cancel, &access) &&
        xl6Pop3Finish(&access, xrtPop3ClientSend(session->Client, line, timeout, access.raw));
}

static inline bool xl6Pop3AuthLine(XL6Pop3Session* session, xstrview line, int64 timeout, xvalue* cancel)
{
    XL6_NativeHandleAccessV1 access = {0};
    return xl6Pop3Borrow(cancel, &access) &&
        xl6Pop3Finish(&access, xrtPop3ClientAuthLine(session->Client, line, timeout, access.raw));
}

static inline bool xl6Pop3Noop(XL6Pop3Session* session, int64 timeout, xvalue* cancel)
{
    XL6_NativeHandleAccessV1 access = {0};
    return xl6Pop3Borrow(cancel, &access) &&
        xl6Pop3Finish(&access, xrtPop3ClientNoop(session->Client, timeout, access.raw));
}

static inline bool xl6Pop3Quit(XL6Pop3Session* session, int64 timeout, xvalue* cancel)
{
    XL6_NativeHandleAccessV1 access = {0};
    return xl6Pop3Borrow(cancel, &access) &&
        xl6Pop3Finish(&access, xrtPop3ClientQuit(session->Client, timeout, access.raw));
}

static inline unsigned int xl6Pop3SaslMechanisms(XL6Pop3Session* session)
{
    return xrtPop3ClientSaslMechanisms(session->Client);
}

static inline unsigned int xl6Pop3Capabilities(XL6Pop3Session* session)
{
    return xrtPop3ClientCapabilities(session->Client);
}

static inline bool xl6Pop3Abort(XL6Pop3Session* session) { return xrtPop3ClientAbort(session->Client); }

static inline unsigned int xl6Pop3State(XL6Pop3Session* session) { return xrtPop3ClientState(session->Client); }

static inline unsigned int xl6Pop3Security(XL6Pop3Session* session) { return xrtPop3ClientSecurity(session->Client); }

static inline bool xl6Pop3Reset(XL6Pop3Session* session, int64 timeout, xvalue* cancel)
{
    XL6_NativeHandleAccessV1 access = {0};
    return xl6Pop3Borrow(cancel, &access) &&
        xl6Pop3Finish(&access, xrtPop3ClientReset(session->Client, timeout, access.raw));
}

static inline bool xl6Pop3Close(XL6Pop3Session* session, int64 timeout)
{
    return xrtPop3ClientClose(session->Client, timeout);
}

/* Omitted strings must not allocate a boxed empty string for each command. */
static inline bool xl6Pop3ShortAuthConfigValid(const XL6Pop3Auth* options, xstrview user, xstrview secret)
{
    return xl6Pop3AuthConfigValid(options, user, secret, (xstrview)XRT_STR_LITERAL(""));
}

static inline bool xl6Pop3ShortAuth(XL6Pop3Session* session, const XL6Pop3Auth* options,
    xstrview user, xstrview secret, int64 timeout)
{
    return xl6Pop3Auth(session, options, user, secret, (xstrview)XRT_STR_LITERAL(""), timeout, NULL);
}

static inline int xl6Pop3ShortCommandReply(XL6Pop3Session* session, xstrview verb, int64 timeout, XL6Pop3Response** out)
{
    return xl6Pop3CommandReply(session, verb, (xstrview)XRT_STR_LITERAL(""), timeout, NULL, out);
}

/* Omitted managed arguments are explicit NULL slots in the same C call. */
#define xl6Pop3ConfigValidDefault xl6Pop3ConfigValid
#define xl6Pop3OpenDefault xl6Pop3Open
#define xl6Pop3OpenCancel xl6Pop3Open
#define xl6Pop3OpenTls xl6Pop3Open
#define xl6Pop3SendDefault xl6Pop3Send
#define xl6Pop3AuthLineDefault xl6Pop3AuthLine
#define xl6Pop3ReceiveDefault xl6Pop3Receive
#define xl6Pop3CommandReplyDefault xl6Pop3CommandReply
#define xl6Pop3AuthDefault xl6Pop3Auth
#define xl6Pop3ResetDefault xl6Pop3Reset
#define xl6Pop3NoopDefault xl6Pop3Noop
#define xl6Pop3QuitDefault xl6Pop3Quit

static inline bool xl6Pop3Login(XL6Pop3Session* session, xstrview username, xstrview password, bool allowPlaintext, int64 timeout, xvalue* cancel)
{
    XL6_NativeHandleAccessV1 access = {0};
    return xl6Pop3Borrow(cancel, &access) &&
        xl6Pop3Finish(&access, xrtPop3ClientLogin(session->Client, username, password, allowPlaintext, timeout, access.raw));
}

#define xl6Pop3LoginDefault xl6Pop3Login

static inline bool xl6Pop3Begin(XL6Pop3Session* session, xstrview verb, xstrview arguments, int64 timeout, xvalue* cancel)
{
    XL6_NativeHandleAccessV1 access = {0};
    return xl6Pop3Borrow(cancel, &access) &&
        xl6Pop3Finish(&access, xrtPop3ClientBegin(session->Client, verb, arguments, timeout, access.raw));
}

#define xl6Pop3BeginDefault xl6Pop3Begin

static inline int xl6Pop3Stat(XL6Pop3Session* session, int64 timeout, xvalue* cancel, xpop3stat* output)
{
    XL6_NativeHandleAccessV1 access = {0};
    return xl6Pop3Borrow(cancel, &access) &&
        xl6Pop3Finish(&access, xrtPop3ClientStat(session->Client, output, timeout, access.raw));
}

#define xl6Pop3StatDefault xl6Pop3Stat

static inline int xl6Pop3List(XL6Pop3Session* session, uint64 message, int64 timeout, xvalue* cancel, xpop3listview* output)
{
    XL6_NativeHandleAccessV1 access = {0};
    return xl6Pop3Borrow(cancel, &access) &&
        xl6Pop3Finish(&access, xrtPop3ClientList(session->Client, message, output, timeout, access.raw));
}

#define xl6Pop3ListDefault xl6Pop3List

static inline bool xl6Pop3ListAll(XL6Pop3Session* session, int64 timeout, xvalue* cancel)
{
    XL6_NativeHandleAccessV1 access = {0};
    return xl6Pop3Borrow(cancel, &access) &&
        xl6Pop3Finish(&access, xrtPop3ClientListAll(session->Client, timeout, access.raw));
}

#define xl6Pop3ListAllDefault xl6Pop3ListAll

static inline bool xl6Pop3UidlAll(XL6Pop3Session* session, int64 timeout, xvalue* cancel)
{
    XL6_NativeHandleAccessV1 access = {0};
    return xl6Pop3Borrow(cancel, &access) &&
        xl6Pop3Finish(&access, xrtPop3ClientUidlAll(session->Client, timeout, access.raw));
}

#define xl6Pop3UidlAllDefault xl6Pop3UidlAll

static inline bool xl6Pop3Retr(XL6Pop3Session* session, uint64 message, int64 timeout, xvalue* cancel)
{
    XL6_NativeHandleAccessV1 access = {0};
    return xl6Pop3Borrow(cancel, &access) &&
        xl6Pop3Finish(&access, xrtPop3ClientRetr(session->Client, message, timeout, access.raw));
}

#define xl6Pop3RetrDefault xl6Pop3Retr

static inline bool xl6Pop3Top(XL6Pop3Session* session, uint64 message, uint64 lines, int64 timeout, xvalue* cancel)
{
    XL6_NativeHandleAccessV1 access = {0};
    return xl6Pop3Borrow(cancel, &access) &&
        xl6Pop3Finish(&access, xrtPop3ClientTop(session->Client, message, lines, timeout, access.raw));
}

#define xl6Pop3TopDefault xl6Pop3Top

static inline bool xl6Pop3Delete(XL6Pop3Session* session, uint64 message, int64 timeout, xvalue* cancel)
{
    XL6_NativeHandleAccessV1 access = {0};
    return xl6Pop3Borrow(cancel, &access) &&
        xl6Pop3Finish(&access, xrtPop3ClientDelete(session->Client, message, timeout, access.raw));
}

#define xl6Pop3DeleteDefault xl6Pop3Delete

static inline int xl6Pop3Next(XL6Pop3Session* session, int64 timeout, xvalue* cancel, int* status, xbytesview* result)
{
    XL6_NativeHandleAccessV1 access = {0};
    if (!xl6Pop3Borrow(cancel, &access)) return -1;
    xstrview view = {0};
    *status = xrtPop3ClientNext(session->Client, &view, timeout, access.raw);
    if (!xl6Pop3Finish(&access, *status != XMAIL_NEXT_ERROR)) return -1;
    const uint8* data = (const uint8*)view.Data;
    if (*status == XMAIL_NEXT_ITEM && !data) data = (const uint8*)"";
    *result = (xbytesview){data, view.Size};
    return 0;
}

#define xl6Pop3NextDefault xl6Pop3Next

static inline int xl6Pop3Line(XL6Pop3Session* session, int64 timeout, xvalue* cancel, xbytesview* result)
{
    XL6_NativeHandleAccessV1 access = {0};
    if (!xl6Pop3Borrow(cancel, &access)) return -1;
    xstrview view = {0};
    if (!xl6Pop3Finish(&access, xrtPop3ClientLine(session->Client, &view, timeout, access.raw))) return -1;
    *result = (xbytesview){(const uint8*)(view.Data ? view.Data : ""), view.Size};
    return 0;
}

#define xl6Pop3LineDefault xl6Pop3Line

static inline int xl6Pop3Uidl(XL6Pop3Session* session, uint64 message, int64 timeout, xvalue* cancel, uint64* number, xbytesview* id)
{
    XL6_NativeHandleAccessV1 access = {0};
    if (!xl6Pop3Borrow(cancel, &access)) return -1;
    xpop3uidlview item;
    if (!xl6Pop3Finish(&access, xrtPop3ClientUidl(session->Client, message, &item, timeout, access.raw))) return -1;
    *number = item.Message;
    *id = (xbytesview){(const uint8*)item.Id.Data, item.Id.Size};
    return 0;
}

#define xl6Pop3UidlDefault xl6Pop3Uidl

static inline int xl6Pop3RetrBytes(XL6Pop3Session* session, uint64 message, size_t maxBytes, int64 timeout, xvalue* cancel, unsigned char** result, size_t* size)
{
    XL6_NativeHandleAccessV1 access = {0};
    if (!xl6Pop3Borrow(cancel, &access)) return -1;
    *result = NULL;
    *size = 0;
    bytes data = xrtPop3ClientRetrBytes(session->Client, message, maxBytes, size, timeout, access.raw);
    if (!xl6Pop3Finish(&access, data != NULL)) {
        xrtFree(data);
        return -1;
    }
    *result = data;
    return 0;
}

#define xl6Pop3RetrBytesDefault xl6Pop3RetrBytes

static inline int xl6Pop3TopBytes(XL6Pop3Session* session, uint64 message, uint64 lines, size_t maxBytes, int64 timeout, xvalue* cancel, unsigned char** result, size_t* size)
{
    XL6_NativeHandleAccessV1 access = {0};
    if (!xl6Pop3Borrow(cancel, &access)) return -1;
    *result = NULL;
    *size = 0;
    bytes data = xrtPop3ClientTopBytes(session->Client, message, lines, maxBytes, size, timeout, access.raw);
    if (!xl6Pop3Finish(&access, data != NULL)) {
        xrtFree(data);
        return -1;
    }
    *result = data;
    return 0;
}

#define xl6Pop3TopBytesDefault xl6Pop3TopBytes

static inline void xl6Pop3DropTree(xmailtree* tree)
{
    xl6MailTreeFree(tree);
}

static inline int xl6Pop3RetrTree(XL6Pop3Session* session, uint64 message,
    const xmailtreelimits* limits, int64 timeout, xvalue* cancel, xmailtree** output)
{
    *output = NULL;
    XL6_NativeHandleAccessV1 access = {0};
    if (!xl6Pop3Borrow(cancel, &access)) return -1;
    xmailtree* tree = xrtCalloc(1, sizeof(*tree));
    bool ok = tree && xrtPop3ClientRetrTree(session->Client, message, limits, tree, timeout, access.raw);
    if (!xl6Pop3Finish(&access, ok)) {
        xerror* error = xrtTakeError();
        if (ok) xl6MailTreeFree(tree);
        else xrtFree(tree);
        if (error) xrtSetErrorTake(error);
        return -1;
    }
    *output = tree;
    return 0;
}

#define xl6Pop3RetrTreeDefault xl6Pop3RetrTree

static inline int xl6Pop3TopWrite(XL6Pop3Session* session, uint64 message, uint64 lines, XL6MailWrite write,
    void* data, size_t maxBytes, int64 timeout, xvalue* cancel, size_t* written)
{
    XL6_NativeHandleAccessV1 access = {0};
    XL6MailSink sink = {write, data};
    if (!xl6Pop3Borrow(cancel, &access)) return 0;
    return xl6Pop3Finish(&access, xrtPop3ClientTopWrite(session->Client, message, lines, maxBytes,
        xl6MailDeliverChunk, &sink, written, timeout, access.raw));
}

#define xl6Pop3TopWriteDefault xl6Pop3TopWrite

static inline int xl6Pop3RetrWrite(XL6Pop3Session* session, uint64 message, XL6MailWrite write,
    void* data, size_t maxBytes, int64 timeout, xvalue* cancel, size_t* written)
{
    XL6_NativeHandleAccessV1 access = {0};
    XL6MailSink sink = {write, data};
    if (!xl6Pop3Borrow(cancel, &access)) return 0;
    return xl6Pop3Finish(&access, xrtPop3ClientRetrWrite(session->Client, message, maxBytes,
        xl6MailDeliverChunk, &sink, written, timeout, access.raw));
}

#define xl6Pop3RetrWriteDefault xl6Pop3RetrWrite

#endif
