#include "xlang_xhttp_sse.h"

struct XL6XhttpSseParser {
    xhttpsseparser Native;
    xhttpsseparser* Active;
    xhttpsseitem Item;
    XL6XhttpSseRead Last;
    xerror* Failure;
};

int xl6XhttpSseParserOpen(const xhttpsseparserconfig* config, XL6XhttpSseParser** result)
{
    *result = NULL;
    XL6XhttpSseParser* parser = xrtCalloc(1, sizeof(*parser));
    if (!parser) return -1;
    if (!xrtHttpSseParserInit(&parser->Native, config)) {
        xrtFree(parser);
        return -1;
    }
    parser->Active = &parser->Native;
    *result = parser;
    return 0;
}

static void releaseActive(XL6XhttpSseParser* parser)
{
    if (parser->Active == &parser->Native) xrtHttpSseParserUnit(parser->Active);
    else xrtHttpSseParserDestroy(parser->Active);
}

void xl6XhttpSseParserDrop(XL6XhttpSseParser* parser)
{
    xrtErrorFree(parser->Failure);
    releaseActive(parser);
    xrtFree(parser);
}

static bool destroySseParser(void* raw)
{
    xl6XhttpSseParserDrop(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XhttpSseParserPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp.sse.parser", .watchAlignment = 1, .callAlignment = 1, .Destroy = destroySseParser
};

static void clearRead(XL6XhttpSseParser* parser)
{
    parser->Item = (xhttpsseitem){0};
    parser->Last = (XL6XhttpSseRead){0};
    if (parser->Failure) {
        xrtErrorFree(parser->Failure);
        parser->Failure = NULL;
    }
}

bool xl6XhttpSseParserReconfigure(XL6XhttpSseParser* parser, const xhttpsseparserconfig* config)
{
    /* Do not discard a partial event or the last diagnostic on failure. */
    xhttpsseparser* replacement = xrtHttpSseParserCreate(config);
    if (!replacement) return false;
    clearRead(parser);
    releaseActive(parser);
    parser->Active = replacement;
    return true;
}

void xl6XhttpSseParserRead(XL6XhttpSseParser* parser, xbytesview input, bool end, XL6XhttpSseRead* result)
{
    clearRead(parser);
    parser->Last.Status = xrtHttpSseParserRead(parser->Active, input, end, &parser->Last.Consumed,
        &parser->Item, &parser->Last.Error);
    if (parser->Last.Status == XHTTP_SSE_PARSE_ERROR) parser->Failure = xrtTakeError();
    parser->Last.Kind = parser->Item.Kind;
    *result = parser->Last;
}

void xl6XhttpSseParserLastRead(const XL6XhttpSseParser* parser, XL6XhttpSseRead* result)
{
    *result = parser->Last;
}

bool xl6XhttpSseParserRaiseCause(const XL6XhttpSseParser* parser)
{
    if (!parser->Failure) return true;
    xrtSetError(parser->Failure);
    return false;
}

void xl6XhttpSseParserItem(const XL6XhttpSseParser* parser, xbytesview* type, xbytesview* data,
    xbytesview* id, xbytesview* comment, uint64* retry)
{
    /* Borrow only while the xlang call copies its result. A failed copy leaves the item available. */
    const xhttpsseitem* item = &parser->Item;
    *type = xl6XhttpSseBytes(item->Message.Type);
    *data = xl6XhttpSseBytes(item->Message.Data);
    *id = xl6XhttpSseBytes(item->Message.LastEventId);
    *comment = xl6XhttpSseBytes(item->Comment);
    *retry = item->Kind == XHTTP_SSE_ITEM_EVENT ? item->Message.Retry : item->Retry;
}

void xl6XhttpSseParserReset(XL6XhttpSseParser* parser)
{
    clearRead(parser);
    xrtHttpSseParserReset(parser->Active);
}

void xl6XhttpSseParserReconnect(XL6XhttpSseParser* parser)
{
    clearRead(parser);
    xrtHttpSseParserReconnect(parser->Active);
}

bool xl6XhttpSseParserTrim(XL6XhttpSseParser* parser)
{
    parser->Item = (xhttpsseitem){0};
    return xrtHttpSseParserTrim(parser->Active);
}

xbytesview xl6XhttpSseParserLastEventId(const XL6XhttpSseParser* parser)
{
    return xl6XhttpSseBytes(xrtHttpSseParserLastEventId(parser->Active));
}

uint64 xl6XhttpSseParserRetry(const XL6XhttpSseParser* parser)
{
    return xrtHttpSseParserRetry(parser->Active);
}
