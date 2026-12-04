#include "xlang_xhttp_url.h"
#include <string.h>

typedef bool (*ParseUrl)(xstrview, xurl*);

typedef struct XL6XhttpUrl {
    xurl url;
    xstrview text;
    ParseUrl parse;
    char* adopted;
    char storage[];
} XL6XhttpUrl;

void xl6XhttpFreeUrl(xurl* url)
{
    XL6XhttpUrl* owner = (XL6XhttpUrl*)url;
    xrtFree(owner->adopted);
    xrtFree(owner);
}

static bool destroyUrl(void* raw)
{
    xl6XhttpFreeUrl(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XhttpUrlPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp.url",
    .watchAlignment = 1,
    .callAlignment = 1,
    .Destroy = destroyUrl,
    .flags = XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF
};

static int publishUrl(XL6XhttpUrl* owner, ParseUrl parse, xurl** output)
{
    if (!parse(owner->text, &owner->url)) {
        xl6XhttpFreeUrl(&owner->url);
        return -1;
    }
    owner->parse = parse;
    *output = &owner->url;
    return 0;
}

static int parseOwnedUrl(xstrview text, ParseUrl parse, xurl** output)
{
    *output = NULL;
    if (text.Size > SIZE_MAX - sizeof(XL6XhttpUrl)) {
        xrtSetErrorKind(XERR_RANGE);
        return -1;
    }
    XL6XhttpUrl* owner = xrtMalloc(sizeof(*owner) + text.Size);
    if (owner == NULL) return -1;
    if (text.Size != 0) memcpy(owner->storage, text.Data, text.Size);
    owner->text = (xstrview){owner->storage, text.Size};
    owner->adopted = NULL;
    return publishUrl(owner, parse, output);
}

int xl6XhttpParseUrl(xstrview text, xurl** output)
{
    return parseOwnedUrl(text, xrtUrlParse, output);
}

int xl6XhttpParseAuthority(xstrview text, xurl** output)
{
    return parseOwnedUrl(text, xrtUrlAuthorityParse, output);
}

int xl6XhttpResolveUrl(const xurl* base, xstrview reference, xurl** output)
{
    *output = NULL;
    size_t length;
    char* text = xrtUrlResolveBuild(base, reference, &length);
    if (text == NULL) return -1;
    XL6XhttpUrl* owner = xrtMalloc(sizeof(*owner));
    if (owner == NULL) {
        xrtFree(text);
        return -1;
    }
    owner->text = (xstrview){text, length};
    owner->adopted = text;
    return publishUrl(owner, xrtUrlParse, output);
}

xstrview xl6XhttpUrlText(const xurl* url)
{
    return ((const XL6XhttpUrl*)url)->text;
}

int xl6XhttpCloneUrl(const xurl* url, xurl** output)
{
    const XL6XhttpUrl* owner = (const XL6XhttpUrl*)url;
    return parseOwnedUrl(owner->text, owner->parse, output);
}

int xl6XhttpNormalizePath(xstrview path, char** text, size_t* length)
{
    *text = xrtUrlPathNormalizeBuild(path, length);
    return *text != NULL ? 0 : -1;
}

int xl6XhttpBuildUrl(const xurl* url, char** text, size_t* length)
{
    *text = xrtUrlBuild(url, length);
    return *text != NULL ? 0 : -1;
}

int xl6XhttpResolveText(const xurl* base, xstrview reference, char** text, size_t* length)
{
    *text = xrtUrlResolveBuild(base, reference, length);
    return *text != NULL ? 0 : -1;
}

typedef bool (*WriteUrl)(const xurl*, void*, size_t, size_t*);

static int writeText(WriteUrl write, const xurl* url, char** text, size_t* length)
{
    *text = NULL;
    if (!write(url, NULL, 0, length)) return -1;
    if (*length == SIZE_MAX) {
        xrtSetErrorKind(XERR_RANGE);
        return -1;
    }
    char* output = xrtMalloc(*length + 1);
    if (output == NULL) return -1;
    if (!write(url, output, *length, length)) {
        xrtFree(output);
        return -1;
    }
    output[*length] = '\0';
    *text = output;
    return 0;
}

int xl6XhttpAuthorityText(const xurl* url, char** text, size_t* length)
{
    return writeText(xrtUrlAuthorityWrite, url, text, length);
}

int xl6XhttpHostText(const xurl* url, char** text, size_t* length)
{
    return writeText(xrtUrlHostWrite, url, text, length);
}

int xl6XhttpTargetText(const xurl* url, char** text, size_t* length)
{
    return writeText(xrtUrlTargetWrite, url, text, length);
}
