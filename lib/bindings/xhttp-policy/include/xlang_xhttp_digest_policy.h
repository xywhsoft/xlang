#ifndef XLANG_XHTTP_DIGEST_POLICY_H
#define XLANG_XHTTP_DIGEST_POLICY_H

#include "xlang_xhttp_policy.h"
#include "xlang_xhttp_digest.h"

typedef struct XL6XhttpDigestChoice {
    uint32 Algorithm;
    uint32 Qop;
    bool UserHash;
} XL6XhttpDigestChoice;

static inline XL6XhttpDigestChoice xl6XhttpChoiceView(xhttpdigestchoice value)
{
    return (XL6XhttpDigestChoice){value.Algorithm, value.Qop, value.UserHash};
}

/* Keep decoded text in the caller's Buffer. For an unknown algorithm the
 * token is a separate slice of the original field. Validate both sources. */
static inline bool xl6XhttpChallengeBorrow(const XL6XhttpDigestChallenge* fields,
    const void* data, size_t size, xbytesview wire, xhttpdigestchallenge* value)
{
    *value = (xhttpdigestchallenge){.Flags = fields->Flags, .Algorithm = fields->Algorithm};
    return xl6XhttpAuthSliceView(data, size, &fields->Realm, &value->Realm) &&
        xl6XhttpAuthSliceView(data, size, &fields->Domain, &value->Domain) &&
        xl6XhttpAuthSliceView(data, size, &fields->Nonce, &value->Nonce) &&
        xl6XhttpAuthSliceView(data, size, &fields->Opaque, &value->Opaque) &&
        xl6XhttpAuthSliceView(wire.Data, wire.Size, &fields->UnknownAlgorithmName, &value->AlgorithmName);
}

static inline int xl6XhttpChooseChallenge(const xhttpdigestpolicy* policy,
    const XL6XhttpDigestChallenge* fields, const void* data, size_t size, xbytesview wire,
    XL6XhttpDigestChoice* output)
{
    xhttpdigestchallenge challenge;
    xhttpdigestchoice selected;
    *output = (XL6XhttpDigestChoice){0};
    if (!xl6XhttpChallengeBorrow(fields, data, size, wire, &challenge)) return XHTTP_DIGEST_CHOOSE_ERROR;
    int status = xrtHttpDigestChallengeChoose(&challenge, policy, &selected);
    if (status == XHTTP_DIGEST_CHOOSE_ACCEPTED) *output = xl6XhttpChoiceView(selected);
    return status;
}

static inline int xl6XhttpChooseResponse(const xhttpresponse* response,
    const xhttpdigestpolicy* policy, bool proxy, void* data, size_t capacity, size_t* size,
    XL6XhttpDigestChallenge* fields, XL6XhttpDigestChoice* output)
{
    xhttpdigestchallenge challenge;
    xhttpdigestchoice selected;
    *fields = (XL6XhttpDigestChallenge){0};
    *output = (XL6XhttpDigestChoice){0};
    *size = 0;
    int status = proxy
        ? xrtHttpResponseProxyDigestChallengeChoose(response, policy, data, capacity, size, &challenge, &selected)
        : xrtHttpResponseDigestChallengeChoose(response, policy, data, capacity, size, &challenge, &selected);
    if (status == XHTTP_NEXT_ITEM) {
        *output = xl6XhttpChoiceView(selected);
        fields->Flags = challenge.Flags;
        fields->Algorithm = challenge.Algorithm;
        if (data) {
            fields->Realm = xl6XhttpAuthSlice(challenge.Realm, data, *size);
            fields->Domain = xl6XhttpAuthSlice(challenge.Domain, data, *size);
            fields->Nonce = xl6XhttpAuthSlice(challenge.Nonce, data, *size);
            fields->Opaque = xl6XhttpAuthSlice(challenge.Opaque, data, *size);
        }
    }
    return status;
}

static inline int xl6XhttpDigestHashInto(uint32 algorithm, xbytesview content,
    void* data, size_t capacity, size_t* size)
{
    return xrtHttpDigestHash(algorithm, content.Data, content.Size, data, capacity, size) ? 1 : 0;
}

static inline int xl6XhttpDigestUserHashInto(uint32 algorithm, xbytesview name,
    xbytesview realm, void* data, size_t capacity, size_t* size)
{
    return xrtHttpDigestUserHash(algorithm, xl6XhttpBytesAsTextView(name),
        xl6XhttpBytesAsTextView(realm), data, capacity, size) ? 1 : 0;
}

static inline int xl6XhttpDigestSecretInto(uint32 algorithm, xbytesview name,
    xbytesview realm, xbytesview password, void* data, size_t capacity, size_t* size)
{
    return xrtHttpDigestSecret(algorithm, xl6XhttpBytesAsTextView(name),
        xl6XhttpBytesAsTextView(realm), xl6XhttpBytesAsTextView(password), data, capacity, size) ? 1 : 0;
}

static inline bool xl6XhttpDigestEqual(xbytesview a, xbytesview b)
{
    return xrtHttpDigestEqual(xl6XhttpBytesAsTextView(a), xl6XhttpBytesAsTextView(b));
}

#endif
