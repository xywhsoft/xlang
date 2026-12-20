#ifndef XLANG_XHTTP_SERVER_H
#define XLANG_XHTTP_SERVER_H

#include "xlang_xhttp_request.h"
#include "xlang_xhttp_server_fields.h"
#include "xlang_xhttp_form_data.h"

extern const XL6_ForeignViewDescriptorV1 xl6XhttpServerRequestPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6XhttpReplyPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6XhttpReplyFieldsPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6XhttpServerExchangePolicy;
extern const XL6_ForeignViewDescriptorV1 xl6XhttpServerResponsePolicy;

typedef struct XL6XhttpReplyCall {
    xhttpreply* Reply;
} XL6XhttpReplyCall;

typedef struct XL6XhttpReplyFieldWatch {
    xhttpheaders* Fields;
} XL6XhttpReplyFieldWatch;

typedef struct XL6XhttpServerAuthority {
    uint32 Flags;
    uint16 Port;
    bool FromTarget;
    XL6XhttpAuthSlice Text, Host, PortText;
} XL6XhttpServerAuthority;

typedef struct XL6XhttpServerTarget {
    uint32 Form, Flags;
    XL6XhttpAuthSlice Text, Scheme, Authority, Path, Query;
    XL6XhttpServerAuthority Host;
} XL6XhttpServerTarget;

static inline int xl6XhttpServerRequestRetain(xhttpserverrequest* request, xhttpserverrequest** output)
{
    *output = xrtHttpServerRequestRef(request);
    return *output ? 0 : -1;
}

static inline xbytesview xl6XhttpServerRequestTarget(const xhttpserverrequest* request)
{
    return xl6XhttpAuthOptionalBytes(xrtHttpServerRequestTarget(request));
}

static inline XL6XhttpServerAuthority xl6XhttpServerAuthorityView(
    const xhttpauthority* host, xstrview base, bool fromTarget)
{
    return (XL6XhttpServerAuthority){
        .Flags = host->Flags, .Port = host->Port, .FromTarget = fromTarget,
        .Text = xl6XhttpAuthSlice(host->Text, base.Data, base.Size),
        .Host = xl6XhttpAuthSlice(host->Host, base.Data, base.Size),
        .PortText = xl6XhttpAuthSlice(host->PortText, base.Data, base.Size)
    };
}

static inline int xl6XhttpServerRequestParseTarget(const xhttpserverrequest* request, XL6XhttpServerTarget* output)
{
    xhttptarget raw;
    if (!xrtHttpServerRequestParseTarget(request, &raw)) return 0;
    const xstrview target = xrtHttpServerRequestTarget(request);
    *output = (XL6XhttpServerTarget){
        .Form = raw.Form, .Flags = raw.Flags,
        .Text = xl6XhttpAuthSlice(raw.Text, target.Data, target.Size),
        .Scheme = xl6XhttpAuthSlice(raw.Scheme, target.Data, target.Size),
        .Authority = xl6XhttpAuthSlice(raw.Authority, target.Data, target.Size),
        .Path = xl6XhttpAuthSlice(raw.Path, target.Data, target.Size),
        .Query = xl6XhttpAuthSlice(raw.Query, target.Data, target.Size),
        .Host = xl6XhttpServerAuthorityView(&raw.Host, target, true)
    };
    return 1;
}

static inline xstrview xl6XhttpServerRequestAuthoritySource(const xhttpserverrequest* request, bool fromTarget)
{
    if (fromTarget) return xrtHttpServerRequestTarget(request);
    const xhttpfield* host = xrtHttpServerRequestHeader(request, XRT_STR_LITERAL("Host"));
    return host ? host->Value : (xstrview){0};
}

static inline int xl6XhttpServerRequestAuthority(const xhttpserverrequest* request,
    XL6XhttpServerAuthority* output)
{
    xhttpauthority raw;
    if (!xrtHttpServerRequestAuthority(request, &raw)) return 0;
    const xstrview target = xrtHttpServerRequestTarget(request);
    const uintptr_t origin = (uintptr_t)target.Data;
    const uintptr_t host = (uintptr_t)raw.Text.Data;
    const bool fromTarget = raw.Text.Data && host >= origin && host - origin <= target.Size &&
        raw.Text.Size <= target.Size - (host - origin);
    *output = xl6XhttpServerAuthorityView(&raw,
        fromTarget ? target : xl6XhttpServerRequestAuthoritySource(request, false), fromTarget);
    return 1;
}

static inline void xl6XhttpServerRequestAuthorityBytes(const xhttpserverrequest* request, bool fromTarget,
    const XL6XhttpAuthSlice* slice, xbytesview* output)
{
    const xstrview base = xl6XhttpServerRequestAuthoritySource(request, fromTarget);
    xl6XhttpAuthSliceBytes(base.Data, base.Size, slice, output);
}

#define XL6_XHTTP_SERVER_READ_FIELDS(Prefix, Type, Section) \
static inline xbytesview xl6Xhttp##Prefix##Section(const Type* owner, xstrview name) \
{ \
    const xhttpfield* field = xrtHttp##Prefix##Section(owner, name); \
    return field ? xl6XhttpPresentBytes(field->Value) : (xbytesview){0}; \
} \
static inline int xl6Xhttp##Prefix##Section##At(const Type* owner, size_t index, xbytesview* name, xbytesview* value) \
{ \
    return xl6XhttpRequestFieldViews(xrtHttp##Prefix##Section##At(owner, index), name, value); \
} \
static inline int xl6Xhttp##Prefix##Section##DataAt(const Type* owner, size_t index, xbytesview* name, xbytesview* value) \
{ \
    const xhttpfield* data = xrtHttp##Prefix##Section##Data(owner); \
    return xl6XhttpRequestFieldViews(data && index < xrtHttp##Prefix##Section##Count(owner) ? data + index : NULL, name, value); \
}

XL6_XHTTP_SERVER_READ_FIELDS(ServerRequest, xhttpserverrequest, Header)
XL6_XHTTP_SERVER_READ_FIELDS(ServerRequest, xhttpserverrequest, Trailer)
XL6_XHTTP_SERVER_READ_FIELDS(Reply, xhttpreply, Header)
XL6_XHTTP_SERVER_READ_FIELDS(Reply, xhttpreply, Trailer)
#undef XL6_XHTTP_SERVER_READ_FIELDS

static inline int xl6XhttpReplyOpen(uint16 status, xhttpreply** output)
{
    *output = xrtHttpReplyCreate(status);
    return *output ? 0 : -1;
}

static inline int xl6XhttpReplyOpenConfig(uint16 status, const xhttpreplyconfig* config, xhttpreply** output)
{
    *output = xrtHttpReplyCreateWithConfig(status, config);
    return *output ? 0 : -1;
}

static inline int xl6XhttpReplyClone(const xhttpreply* reply, xhttpreply** output)
{
    *output = xrtHttpReplyClone(reply);
    return *output ? 0 : -1;
}

static inline bool xl6XhttpReplySetReason(xhttpreply* reply, xbytesview reason)
{
    return xrtHttpReplySetReason(reply, xl6XhttpBytesAsTextView(reason));
}

static inline xbytesview xl6XhttpReplyReason(const xhttpreply* reply)
{
    return xl6XhttpPresentBytes(xrtHttpReplyReason(reply));
}

#define XL6_XHTTP_REPLY_WRITE_FIELD(Name) \
static inline bool xl6XhttpReply##Name(xhttpreply* reply, xbytesview name, xbytesview value) \
{ \
    return xrtHttpReply##Name(reply, xl6XhttpBytesAsTextView(name), xl6XhttpBytesAsTextView(value)); \
}

XL6_XHTTP_REPLY_WRITE_FIELD(AddHeader)
XL6_XHTTP_REPLY_WRITE_FIELD(SetHeader)
XL6_XHTTP_REPLY_WRITE_FIELD(AddTrailer)
XL6_XHTTP_REPLY_WRITE_FIELD(SetTrailer)
#undef XL6_XHTTP_REPLY_WRITE_FIELD

static inline bool xl6XhttpReplySetBytes(xhttpreply* reply, xbytesview data, xbytesview contentType)
{
    return xrtHttpReplySetBytes(reply, data, xl6XhttpBytesAsTextView(contentType));
}

static inline int xl6XhttpReplyRetainBody(const xhttpreply* reply, xhttpbody** output)
{
    xhttpbody* body = xrtHttpReplyBody(reply);
    *output = NULL;
    return body ? xl6XhttpBodyRetain(body, output) : 0;
}

static inline int xl6XhttpServerExchangeOpen(const xhttp1serverconfig* config, xhttp1serverexchange** output)
{
    *output = xrtHttp1ServerExchangeCreate(config, NULL);
    return *output ? 0 : -1;
}

static inline int xl6XhttpServerExchangeFeed(xhttp1serverexchange* exchange, xbytesview data, bool end, size_t* consumed)
{
    *consumed = 0;
    xhttp1serverfeedstatus status = xrtHttp1ServerExchangeFeed(exchange, data, end, consumed);
    if (status == XHTTP1_SERVER_FEED_ERROR && xrtHttp1ServerExchangeError(exchange)) xrtClearError();
    return status;
}

static inline int xl6XhttpServerExchangeRequest(const xhttp1serverexchange* exchange, xhttpserverrequest** output)
{
    const xhttpserverrequest* request = xrtHttp1ServerExchangeRequest(exchange);
    *output = request ? xrtHttpServerRequestRef((xhttpserverrequest*)request) : NULL;
    return !request || *output ? 0 : -1;
}

#define XL6_XHTTP_SERVER_ERROR_ACCESSORS(Prefix, Raw, Native) \
static inline bool xl6Xhttp##Prefix##HasError(const Raw* object) \
{ \
    return Native(object) != NULL; \
} \
static inline int32 xl6Xhttp##Prefix##ErrorCode(const Raw* object) \
{ \
    return xrtErrorCode(Native(object)); \
} \
static inline bool xl6Xhttp##Prefix##RaiseCause(const Raw* object) \
{ \
    const xerror* error = Native(object); \
    if (!error) return true; \
    xrtSetError(error); \
    return false; \
}

XL6_XHTTP_SERVER_ERROR_ACCESSORS(ServerExchange, xhttp1serverexchange, xrtHttp1ServerExchangeError)
XL6_XHTTP_SERVER_ERROR_ACCESSORS(ServerResponse, xhttp1serverresponse, xrtHttp1ServerResponseError)
#undef XL6_XHTTP_SERVER_ERROR_ACCESSORS

static inline int xl6XhttpServerResponseInform(uint32 version, const xhttpreply* reply, xhttp1serverresponse** output)
{
    *output = xrtHttp1ServerResponseInform(version, reply);
    return *output ? 0 : -1;
}

static inline int xl6XhttpServerResponsePrepare(uint32 version, xbytesview method, uint32 flags,
    const xhttpreply* reply, xhttp1serverresponse** output)
{
    *output = xrtHttp1ServerResponsePrepare(version, xl6XhttpBytesAsTextView(method), flags, reply);
    return *output ? 0 : -1;
}

static inline int xl6XhttpServerResponseCreate(const xhttpserverrequest* request,
    const xhttpreply* reply, xhttp1serverresponse** output)
{
    *output = xrtHttp1ServerResponseCreate(request, reply);
    return *output ? 0 : -1;
}

static inline int xl6XhttpServerResponseOutput(xhttp1serverresponse* response, size_t max,
    int* status, xbytesview* data)
{
    *status = xrtHttp1ServerResponseOutput(response, max, data);
    return *status == XHTTP1_SERVER_OUTPUT_ERROR ? -1 : 0;
}

static inline int xl6XhttpServerResponseWait(xhttp1serverresponse* response, xfuture** output)
{
    *output = xrtHttp1ServerResponseWait(response);
    return *output ? 0 : -1;
}

int xl6XhttpServerResponseSource(uint32, xbytesview, uint32, uint16, xbytesview,
    const xhttpheaders*, const xhttpheaders*, xhttpbody*, xhttp1serverresponse**);
int xl6XhttpServerResponseBytes(uint32, xbytesview, uint32, uint16, xbytesview,
    const xhttpheaders*, const xhttpheaders*, xbytesview, char**, size_t*);
int xl6XhttpServerWireBody(xhttpbody*, bool, bool, xhttp1serverresponse**);
int xl6XhttpServerWireChunks(xhttpbodychunk* const*, size_t, bool, bool, xhttp1serverresponse**);

#endif
