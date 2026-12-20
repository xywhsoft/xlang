#ifndef XLANG_XSSH_IDENTITY_H
#define XLANG_XSSH_IDENTITY_H

#include "xlang_xssh_messages.h"

typedef struct XL6SshPrivateKeyView {
    XL6SshRange Blob;
    XL6SshRange Cipher;
    XL6SshRange Kdf;
    XL6SshRange KdfOptions;
    uint32 KeyCount;
    XL6SshRange PublicKeys;
    XL6SshRange PrivateList;
} XL6SshPrivateKeyView;

typedef struct XL6SshPrivatePublicCursor {
    XL6SshRange Source;
    size_t Position;
    uint32 Remaining;
} XL6SshPrivatePublicCursor;

typedef struct XL6SshEd25519IdentityView {
    XL6SshRange PublicKeyBlob;
    XL6SshRange Seed;
    XL6SshRange PublicKey;
    XL6SshRange Comment;
} XL6SshEd25519IdentityView;

/* Return absolute ranges in the caller's mutable buffer. Do not retain
 * addresses, even in an iterator or between reading and signing. */
static inline XL6SshPrivateKeyView xl6SshPrivateView(const void* input, xsshopensshprivatekey key)
{
    return (XL6SshPrivateKeyView){
        xl6SshMessageRange(input, key.Blob.Data, key.Blob.Size),
        xl6SshMessageRange(input, key.Cipher.Data, key.Cipher.Size),
        xl6SshMessageRange(input, key.Kdf.Data, key.Kdf.Size),
        xl6SshMessageRange(input, key.KdfOptions.Data, key.KdfOptions.Size),
        key.KeyCount,
        xl6SshMessageRange(input, key.PublicKeys.Data, key.PublicKeys.Size),
        xl6SshMessageRange(input, key.PrivateList.Data, key.PrivateList.Size)
    };
}

static inline int xl6SshPrivateKeyRead(const void* input, size_t length, const XL6SshRange* blob,
                                       XL6SshPrivateKeyView* result)
{
    xbytesview value;
    xsshopensshprivatekey key;
    *result = (XL6SshPrivateKeyView){0};
    if (!xl6SshMessagePayload(input, length, blob, &value)) return XSSH_ERROR_ARGUMENT;
    int code = xrtSshPrivateKeyRead(value, &key);
    if (code == XSSH_OK) *result = xl6SshPrivateView(input, key);
    return code;
}

static inline int xl6SshPrivateKeyReadAll(const void* input, size_t length, XL6SshPrivateKeyView* result)
{
    return xl6SshPrivateKeyRead(input, length, NULL, result);
}

/* Translate just the PEM format/lookup diagnostics represented by the SSH
 * status. Preserve the caller's diagnostic, including its original cause. */
static inline int xl6SshPemDecode(xstrview text, void* output, size_t capacity, size_t* size, xsshopensshprivatekey* key)
{
    xerror* prior = xrtTakeError();
    int code = xrtSshPrivateKeyPemRead(text, output, capacity, size, key);
    const xerror* error = xrtGetError();
    if (prior) {
        xrtSetErrorTake(prior);
    } else if (code == XSSH_ERROR_PROTOCOL && error &&
               ((xrtErrorKind(error) == XERR_NOT_FOUND &&
                 xrtErrorFind(error, "xrt.pem", XPEM_ERROR_NOT_FOUND) == error) ||
                (xrtErrorKind(error) == XERR_PROTOCOL &&
                 (xrtErrorFind(error, "xrt.pem", XPEM_ERROR_BOUNDARY) == error ||
                  xrtErrorFind(error, "xrt.pem", XPEM_ERROR_LABEL) == error ||
                  xrtErrorFind(error, "xrt.pem", XPEM_ERROR_BODY) == error)))) {
        xrtClearError();
    }
    return code;
}

static inline int xl6SshPrivateKeyPemReadSize(const void* text, size_t length, size_t* size)
{
    *size = 0;
    return xl6SshPemDecode((xstrview){text, length}, NULL, 0, size, NULL);
}

static inline int xl6SshPrivateKeyPemRead(const void* text, size_t length, void* output, size_t capacity,
                                          XL6SshPrivateKeyView* result)
{
    xsshopensshprivatekey key;
    size_t size = 0;
    *result = (XL6SshPrivateKeyView){0};
    if (xrtMemRangesOverlap(text, length, output, capacity)) return XSSH_ERROR_ARGUMENT;
    if (!capacity) return XSSH_ERROR_SPACE;
    int code = xl6SshPemDecode((xstrview){text, length}, output, capacity, &size, &key);
    if (code == XSSH_OK) *result = xl6SshPrivateView(output, key);
    /* A decoded block can fail the inner container check after being written.
     * Keep the upstream no-write contract on argument and capacity errors. */
    else if (code == XSSH_ERROR_PROTOCOL || code == XSSH_ERROR_STATE) xrtSecureZero(output, capacity);
    return code;
}

/* XRT reparses Blob in each of these three operations. Never trust fields
 * or counts from an earlier view of the same (possibly changed) buffer. */
static inline int xl6SshPrivateKeyIsEncrypted(const void* input, size_t length, const XL6SshRange* blob,
                                              bool* encrypted)
{
    xsshopensshprivatekey key = {0};
    *encrypted = false;
    if (!xl6SshMessagePayload(input, length, blob, &key.Blob)) return XSSH_ERROR_ARGUMENT;
    return xrtSshPrivateKeyIsEncrypted(&key, encrypted);
}

static inline int xl6SshPrivateKeyPublicsInit(const void* input, size_t length, const XL6SshRange* blob,
                                              XL6SshPrivatePublicCursor* result)
{
    xsshopensshprivatekey key = {0};
    xsshprivatekeypublics list;
    *result = (XL6SshPrivatePublicCursor){0};
    if (!xl6SshMessagePayload(input, length, blob, &key.Blob)) return XSSH_ERROR_ARGUMENT;
    int code = xrtSshPrivateKeyPublicsInit(&key, &list);
    if (code == XSSH_OK) {
        result->Source = xl6SshMessageRange(input, list.Reader.Source.Data, list.Reader.Source.Size);
        result->Position = list.Reader.Position;
        result->Remaining = list.Remaining;
    }
    return code;
}

static inline int xl6SshPrivateKeyPublicsNext(const void* input, size_t length, const XL6SshPrivatePublicCursor* cursor,
                                              XL6SshPrivatePublicCursor* next, XL6SshRange* result)
{
    xsshprivatekeypublics list;
    xbytesview item;
    *next = *cursor;
    *result = (XL6SshRange){0};
    if (!xl6SshMessagePayload(input, length, &cursor->Source, &list.Reader.Source) ||
        cursor->Position > list.Reader.Source.Size) return XSSH_ERROR_ARGUMENT;
    list.Reader.Position = cursor->Position;
    list.Remaining = cursor->Remaining;
    int code = xrtSshPrivateKeyPublicsNext(&list, &item);
    if (code == XSSH_OK) {
        next->Position = list.Reader.Position;
        next->Remaining = list.Remaining;
        *result = xl6SshMessageRange(input, item.Data, item.Size);
    }
    return code;
}

static inline int xl6SshPrivateKeyEd25519Read(const void* input, size_t length, const XL6SshRange* blob,
                                              XL6SshEd25519IdentityView* result)
{
    xsshopensshprivatekey key = {0};
    xsshed25519identity value;
    *result = (XL6SshEd25519IdentityView){0};
    if (!xl6SshMessagePayload(input, length, blob, &key.Blob)) return XSSH_ERROR_ARGUMENT;
    int code = xrtSshPrivateKeyEd25519Read(&key, &value);
    if (code == XSSH_OK) {
        result->PublicKeyBlob = xl6SshMessageRange(input, value.PublicKeyBlob.Data, value.PublicKeyBlob.Size);
        result->Seed = xl6SshMessageRange(input, value.Seed.Data, value.Seed.Size);
        result->PublicKey = xl6SshMessageRange(input, value.PublicKey.Data, value.PublicKey.Size);
        result->Comment = xl6SshMessageRange(input, value.Comment.Data, value.Comment.Size);
    }
    return code;
}

static inline bool xl6SshIdentityFields(const void* input, size_t length, const XL6SshEd25519IdentityView* view,
                                         xsshed25519identity* key)
{
    return xl6SshMessagePayload(input, length, &view->PublicKeyBlob, &key->PublicKeyBlob) &&
           xl6SshMessagePayload(input, length, &view->Seed, &key->Seed) &&
           xl6SshMessagePayload(input, length, &view->PublicKey, &key->PublicKey) &&
           xl6SshMessagePayload(input, length, &view->Comment, &key->Comment);
}

static inline int xl6SshPrivateKeyEd25519Sign(const void* input, size_t length, const XL6SshEd25519IdentityView* view,
                                              xbytesview message, void* output, size_t capacity)
{
    xsshed25519identity key;
    if (!xl6SshIdentityFields(input, length, view, &key) ||
        xrtMemRangesOverlap(input, length, output, capacity)) return XSSH_ERROR_ARGUMENT;
    if (capacity < XSSH_ED25519_SIGNATURE_SIZE) return XSSH_ERROR_SPACE;
    return xrtSshPrivateKeyEd25519Sign(&key, message, output);
}

static inline int xl6SshPrivateKeyEd25519SignatureWrite(const void* input, size_t length,
                                                       const XL6SshEd25519IdentityView* view, xbytesview message,
                                                       void* output, size_t capacity, size_t* written)
{
    xsshed25519identity key;
    xsshwriter writer = {output, capacity, 0};
    *written = 0;
    if (!xl6SshIdentityFields(input, length, view, &key) ||
        xrtMemRangesOverlap(input, length, output, capacity)) return XSSH_ERROR_ARGUMENT;
    int code = xrtSshPrivateKeyEd25519SignatureWrite(&writer, &key, message);
    if (code == XSSH_OK) *written = writer.Size;
    return code;
}

#endif
