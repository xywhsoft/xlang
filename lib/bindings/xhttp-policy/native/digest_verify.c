#include "xlang_xhttp_digest_verify.h"

static bool digestInputs(const XL6XhttpDigestCredentials* auth, const void* decoded, size_t length,
    const XL6XhttpDigestChallenge* fields, const void* data, size_t size,
    xbytesview secret, xbytesview method, xbytesview target, xbytesview entity, uint32 flags,
    xhttpdigestauth* parsed, xhttpdigestchallenge* challenge, xhttpdigestverification* verification)
{
    if (!xl6XhttpDigestAuthBorrow(auth, decoded, length, (xbytesview){0}, parsed) ||
        !xl6XhttpChallengeBorrow(fields, data, size, (xbytesview){0}, challenge)) return false;
    *verification = (xhttpdigestverification){
        .Flags = flags, .Auth = parsed, .Challenge = challenge, .Secret = xl6XhttpBytesAsTextView(secret),
        .Method = xl6XhttpBytesAsTextView(method), .RequestTarget = xl6XhttpBytesAsTextView(target),
        .EntityHash = xl6XhttpBytesAsTextView(entity)
    };
    return true;
}

int xl6XhttpDigestCheck(const XL6XhttpDigestCredentials* auth, const void* decoded, size_t length,
    const XL6XhttpDigestChallenge* fields, const void* data, size_t size,
    xbytesview secret, xbytesview method, xbytesview target, xbytesview entity, uint32 flags)
{
    xhttpdigestauth parsed;
    xhttpdigestchallenge challenge;
    xhttpdigestverification verification;
    if (!digestInputs(auth, decoded, length, fields, data, size, secret, method, target, entity,
            flags, &parsed, &challenge, &verification)) return XHTTP_DIGEST_VERIFY_ERROR;
    return xrtHttpDigestProofVerify(&verification);
}

int xl6XhttpDigestCheckNonce(const XL6XhttpDigestCredentials* auth, const void* decoded, size_t length,
    const XL6XhttpDigestChallenge* fields, const void* data, size_t size,
    xbytesview secret, xbytesview method, xbytesview target, xbytesview key, xbytesview context,
    int64 now, int64 lifetime, int64 skew, xbytesview entity, uint32 flags, int64* issued)
{
    xhttpdigestauth parsed;
    xhttpdigestchallenge challenge;
    xhttpdigestverification verification;
    *issued = 0;
    if (!digestInputs(auth, decoded, length, fields, data, size, secret, method, target, entity,
            flags, &parsed, &challenge, &verification)) return XHTTP_DIGEST_VERIFY_ERROR;
    return xrtHttpDigestVerify(&verification, key, context, now, lifetime, skew, issued);
}

int xl6XhttpDigestHeader(const XL6XhttpDigestChallenge* fields, const void* data, size_t size,
    const XL6XhttpDigestChoice* selected, xbytesview user, xbytesview secret, xbytesview method,
    xbytesview target, xbytesview client, uint32 count, xbytesview entity, uint32 flags, xbytesview language,
    void* output, size_t capacity, size_t* written)
{
    xhttpdigestchallenge challenge;
    if (!xl6XhttpChallengeBorrow(fields, data, size, (xbytesview){0}, &challenge)) return 0;
    const xhttpdigestchoice choice = {selected->Algorithm, selected->Qop, selected->UserHash};
    const xhttpdigestclientauth input = {
        .Flags = flags, .Challenge = &challenge, .Choice = &choice,
        .Username = xl6XhttpBytesAsTextView(user), .UsernameLanguage = xl6XhttpBytesAsTextView(language),
        .Secret = xl6XhttpBytesAsTextView(secret), .Method = xl6XhttpBytesAsTextView(method),
        .RequestTarget = xl6XhttpBytesAsTextView(target), .Cnonce = xl6XhttpBytesAsTextView(client),
        .EntityHash = xl6XhttpBytesAsTextView(entity), .NonceCount = count
    };
    /* The optional userhash and response borrow the temporary digest text.
     * Serialize the header before clearing its backing storage. */
    uint8 storage[2 * XHTTP_DIGEST_MAX_TEXT_SIZE];
    xhttpdigestauth auth;
    size_t used;
    bool ok = xrtHttpDigestClientAuth(&input, storage, sizeof(storage), &used, &auth) &&
        xrtHttpDigestAuthWrite(&auth, output, capacity, written);
    xrtSecureZero(storage, sizeof(storage));
    return ok ? 1 : 0;
}
