#ifndef XLANG_XHTTP_LISTS_H
#define XLANG_XHTTP_LISTS_H

#include "xlang_xhttp_headers.h"
#include "xlang_xhttp_parameter.h"
#include "xlang_xhttp_url.h"

typedef struct XL6XhttpLinkReader XL6XhttpLinkReader;
extern const XL6_ForeignViewDescriptorV1 xl6XhttpLinkReaderPolicy;
int xl6LinkOpen(xbytesview, XL6XhttpLinkReader**);
int xl6LinkFields(const xhttpheaders*, XL6XhttpLinkReader**);
void xl6LinkDrop(XL6XhttpLinkReader*);
void xl6LinkRewind(XL6XhttpLinkReader*);
int xl6LinkParse(XL6XhttpLinkReader*);
int xl6LinkNext(XL6XhttpLinkReader*);
unsigned xl6LinkFlags(const XL6XhttpLinkReader*);
xbytesview xl6LinkElement(const XL6XhttpLinkReader*);
xbytesview xl6LinkTarget(const XL6XhttpLinkReader*);
xbytesview xl6LinkParameters(const XL6XhttpLinkReader*);

typedef struct XL6XhttpViaReader XL6XhttpViaReader;
extern const XL6_ForeignViewDescriptorV1 xl6XhttpViaReaderPolicy;
int xl6ViaOpen(xbytesview, XL6XhttpViaReader**);
int xl6ViaFields(const xhttpheaders*, XL6XhttpViaReader**);
void xl6ViaDrop(XL6XhttpViaReader*);
void xl6ViaRewind(XL6XhttpViaReader*);
int xl6ViaParse(XL6XhttpViaReader*);
int xl6ViaNext(XL6XhttpViaReader*);
unsigned xl6ViaFlags(const XL6XhttpViaReader*);
xbytesview xl6ViaElement(const XL6XhttpViaReader*);
xbytesview xl6ViaProtocolName(const XL6XhttpViaReader*);
xbytesview xl6ViaProtocolVersion(const XL6XhttpViaReader*);
xbytesview xl6ViaReceivedBy(const XL6XhttpViaReader*);
xbytesview xl6ViaPseudonym(const XL6XhttpViaReader*);
xbytesview xl6ViaPort(const XL6XhttpViaReader*);
xbytesview xl6ViaComment(const XL6XhttpViaReader*);

typedef struct XL6XhttpForwardedReader XL6XhttpForwardedReader;
extern const XL6_ForeignViewDescriptorV1 xl6XhttpForwardedReaderPolicy;
int xl6ForwardedOpen(xbytesview, XL6XhttpForwardedReader**);
int xl6ForwardedFields(const xhttpheaders*, XL6XhttpForwardedReader**);
void xl6ForwardedDrop(XL6XhttpForwardedReader*);
void xl6ForwardedRewind(XL6XhttpForwardedReader*);
int xl6ForwardedParse(XL6XhttpForwardedReader*);
int xl6ForwardedNext(XL6XhttpForwardedReader*);
unsigned xl6ForwardedFlags(const XL6XhttpForwardedReader*);
xbytesview xl6ForwardedElement(const XL6XhttpForwardedReader*);

size_t xl6LinkParamCount(const XL6XhttpLinkReader*);
size_t xl6LinkLanguageCount(const XL6XhttpLinkReader*);
int xl6LinkParam(const XL6XhttpLinkReader*, xbytesview, int*, uint32*, xbytesview*, xbytesview*);
int xl6LinkRelation(const XL6XhttpLinkReader*, xbytesview);
int xl6LinkAnchor(const XL6XhttpLinkReader*, char**, size_t*);
int xl6LinkTitle(const XL6XhttpLinkReader*, char**, size_t*);
int xl6LinkResolve(const XL6XhttpLinkReader*, const xurl*, char**, size_t*);
int xl6LinkAnchorWrite(const XL6XhttpLinkReader*, void*, size_t, size_t*);
int xl6LinkTitleWrite(const XL6XhttpLinkReader*, void*, size_t, size_t*);
int xl6LinkResolveWrite(const XL6XhttpLinkReader*, const xurl*, void*, size_t, size_t*);

int xl6ViaDecode(const XL6XhttpViaReader*, void*, size_t, size_t*);

int xl6ForwardedCount(const XL6XhttpForwardedReader*, size_t*);
size_t xl6ForwardedPairCount(const XL6XhttpForwardedReader*);
int xl6ForwardedPairNext(XL6XhttpForwardedReader*, int*, uint32*, xbytesview*, xbytesview*);
int xl6ForwardedGet(const XL6XhttpForwardedReader*, unsigned, int*, uint32*, xbytesview*, xbytesview*);

static inline bool xl6LinkValid(xbytesview input)
{
    xerror* saved = xrtTakeError();
    bool ok = xrtHttpLinkValid(xl6XhttpBytesAsTextView(input));
    xrtSetErrorTake(saved);
    return ok;
}

static inline bool xl6ViaValid(xbytesview input)
{
    xerror* saved = xrtTakeError();
    bool ok = xrtHttpViaValid(xl6XhttpBytesAsTextView(input));
    xrtSetErrorTake(saved);
    return ok;
}

static inline bool xl6ForwardedValid(xbytesview input)
{
    xerror* saved = xrtTakeError();
    bool ok = xrtHttpForwardedValid(xl6XhttpBytesAsTextView(input));
    xrtSetErrorTake(saved);
    return ok;
}

static inline bool xl6ForwardedNodeValid(xbytesview input)
{
    xerror* saved = xrtTakeError();
    bool ok = xrtHttpForwardedNodeValid(xl6XhttpBytesAsTextView(input));
    xrtSetErrorTake(saved);
    return ok;
}

static inline bool xl6ForwardedHostValid(xbytesview input)
{
    xerror* saved = xrtTakeError();
    bool ok = xrtHttpForwardedHostValid(xl6XhttpBytesAsTextView(input));
    xrtSetErrorTake(saved);
    return ok;
}

static inline bool xl6ForwardedProtoValid(xbytesview input)
{
    xerror* saved = xrtTakeError();
    bool ok = xrtHttpForwardedProtoValid(xl6XhttpBytesAsTextView(input));
    xrtSetErrorTake(saved);
    return ok;
}

typedef struct XL6XhttpListWriter XL6XhttpListWriter;
extern const XL6_ForeignViewDescriptorV1 xl6XhttpListWriterPolicy;
int xl6ListCreate(XL6XhttpListWriter**);
void xl6ListDestroy(XL6XhttpListWriter*);
void xl6ListClear(XL6XhttpListWriter*);
size_t xl6ListCount(const XL6XhttpListWriter*);
bool xl6ListLink(XL6XhttpListWriter*, xbytesview, xbytesview);
bool xl6ListParameter(XL6XhttpListWriter*, xbytesview, xbytesview, unsigned);
bool xl6ListVia(XL6XhttpListWriter*, xbytesview, xbytesview, xbytesview, xbytesview, xbytesview, unsigned);
bool xl6ListForwarded(XL6XhttpListWriter*, xbytesview, xbytesview, xbytesview, xbytesview);
bool xl6ListExtension(XL6XhttpListWriter*, xbytesview, xbytesview);
int xl6ListWriteOne(XL6XhttpListWriter*, size_t, void*, size_t, size_t*);
int xl6ListWrite(XL6XhttpListWriter*, void*, size_t, size_t*);
int xl6ListBuild(XL6XhttpListWriter*, char**, size_t*);

#endif
