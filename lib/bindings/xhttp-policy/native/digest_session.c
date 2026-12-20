#include "xlang_xhttp_digest_session.h"

static bool digestConfig(const XL6XhttpDigestChallenge* fields, const void* data, size_t size,
    const XL6XhttpDigestChoice* selected, xbytesview user, xbytesview secret, xbytesview client,
    uint32 flags, xbytesview language, xhttpdigestchallenge* challenge, xhttpdigestchoice* choice,
    xhttpdigestsessionconfig* config)
{
    if (!xl6XhttpChallengeBorrow(fields, data, size, (xbytesview){0}, challenge)) return false;
    *choice = (xhttpdigestchoice){selected->Algorithm, selected->Qop, selected->UserHash};
    *config = (xhttpdigestsessionconfig){
        .Flags = flags, .Challenge = challenge, .Choice = choice,
        .Username = xl6XhttpBytesAsTextView(user), .UsernameLanguage = xl6XhttpBytesAsTextView(language),
        .Secret = xl6XhttpBytesAsTextView(secret), .Cnonce = xl6XhttpBytesAsTextView(client)
    };
    return true;
}

int xl6XhttpDigestCreate(const XL6XhttpDigestChallenge* fields, const void* data, size_t size,
    const XL6XhttpDigestChoice* selected, xbytesview user, xbytesview secret, xbytesview client,
    uint32 flags, xbytesview language, xhttpdigestsession** output)
{
    xhttpdigestchallenge challenge;
    xhttpdigestchoice choice;
    xhttpdigestsessionconfig config;
    *output = NULL;
    if (!digestConfig(fields, data, size, selected, user, secret, client, flags, language,
            &challenge, &choice, &config)) return -1;
    *output = xrtHttpDigestSessionCreate(&config);
    return *output ? 0 : -1;
}

bool xl6XhttpDigestUpdate(xhttpdigestsession* session, const XL6XhttpDigestChallenge* fields,
    const void* data, size_t size, const XL6XhttpDigestChoice* selected,
    xbytesview user, xbytesview secret, xbytesview client, uint32 flags, xbytesview language)
{
    xhttpdigestchallenge challenge;
    xhttpdigestchoice choice;
    xhttpdigestsessionconfig config;
    return digestConfig(fields, data, size, selected, user, secret, client, flags, language,
        &challenge, &choice, &config) && xrtHttpDigestSessionUpdate(session, &config);
}

/* Allocate the result holder before asking the session to reserve a count.
 * Until a take succeeds the holder owns both native outputs. */
int xl6XhttpDigestPrepare(xhttpdigestsession* session, const xhttprequest* request, bool proxy,
    xbytesview entity, uint32 form, xbytesview target, XL6XhttpDigestPrepared** output)
{
    xhttp1requestoptions options;
    xrtHttp1RequestOptionsInit(&options);
    options.TargetForm = form;
    if (target.Size || form == XHTTP1_TARGET_CUSTOM)
        options.CustomTarget = xl6XhttpBytesAsTextView(target);
    *output = NULL;
    XL6XhttpDigestPrepared* value = xrtCalloc(1, sizeof(*value));
    if (!value) return -1;
    const xstrview hash = xl6XhttpBytesAsTextView(entity);
    value->Plan = proxy ? xrtHttp1RequestPrepareProxyDigest(request, &options, session, hash, &value->Exchange)
        : xrtHttp1RequestPrepareDigest(request, &options, session, hash, &value->Exchange);
    if (!value->Plan) {
        xrtFree(value);
        return -1;
    }
    *output = value;
    return 0;
}

void xl6XhttpDigestPreparedDrop(XL6XhttpDigestPrepared* value)
{
    if (!value) return;
    if (value->Plan) xrtHttp1RequestPlanDestroy(value->Plan);
    xrtHttpDigestExchangeRelease(value->Exchange);
    xrtFree(value);
}

int xl6XhttpDigestPreparedPlan(XL6XhttpDigestPrepared* value, xhttp1requestplan** output)
{
    if (!value->Plan) { xrtSetErrorKind(XERR_STATE); return -1; }
    *output = value->Plan;
    value->Plan = NULL;
    return 0;
}

int xl6XhttpDigestPreparedExchange(XL6XhttpDigestPrepared* value, xhttpdigestexchange** output)
{
    if (!value->Exchange) { xrtSetErrorKind(XERR_STATE); return -1; }
    *output = value->Exchange;
    value->Exchange = NULL;
    return 0;
}

static bool releaseSession(void* value)
{
    xrtHttpDigestSessionRelease(value);
    return true;
}

static bool releaseExchange(void* value)
{
    xrtHttpDigestExchangeRelease(value);
    return true;
}

static bool releasePrepared(void* value)
{
    xl6XhttpDigestPreparedDrop(value);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XhttpDigestSessionPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp-policy.digest-session", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = releaseSession
};

const XL6_ForeignViewDescriptorV1 xl6XhttpDigestExchangePolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp-policy.digest-exchange", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = releaseExchange
};

const XL6_ForeignViewDescriptorV1 xl6XhttpDigestPreparedPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp-policy.digest-prepared", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = releasePrepared
};
