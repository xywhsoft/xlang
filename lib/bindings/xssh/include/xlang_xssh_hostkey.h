#ifndef XLANG_XSSH_HOSTKEY_H
#define XLANG_XSSH_HOSTKEY_H

#include "xlang_xssh_messages.h"

typedef struct XL6SshPublicKeyView {
    XL6SshRange Algorithm;
    XL6SshRange Parameters;
} XL6SshPublicKeyView;

typedef struct XL6SshSignatureView {
    XL6SshRange Algorithm;
    XL6SshRange Signature;
} XL6SshSignatureView;

typedef struct XL6SshPublicKeyLine {
    XL6SshRange Options;
    XL6SshRange Algorithm;
    XL6SshRange Base64;
    XL6SshRange Comment;
    size_t BlobSize;
} XL6SshPublicKeyLine;

/* Optional text fields may be NULL. No pointer escapes the call. */
static inline XL6SshRange xl6SshTextRange(xstrview source, xstrview field)
{
    return field.Data ? xl6SshMessageRange(source.Data, field.Data, field.Size) : (XL6SshRange){0};
}

static inline bool xl6SshTextField(xstrview source, XL6SshRange field, xstrview* result)
{
    if (field.Offset > source.Size || field.Size > source.Size - field.Offset) return false;
    result->Data = source.Data ? source.Data + field.Offset : NULL;
    result->Size = field.Size;
    return true;
}

static inline XL6SshPublicKeyView xl6SshKeyView(const void* input, xsshpublickey value)
{
    return (XL6SshPublicKeyView){
        xl6SshMessageRange(input, value.Algorithm.Data, value.Algorithm.Size),
        xl6SshMessageRange(input, value.Parameters.Data, value.Parameters.Size)
    };
}

static inline int xl6SshPublicKeyRead(const void* input, size_t length, const XL6SshRange* range,
                                         XL6SshPublicKeyView* result)
{
    xbytesview blob;
    *result = (XL6SshPublicKeyView){0};
    if (!xl6SshMessagePayload(input, length, range, &blob)) return XSSH_ERROR_ARGUMENT;
    xsshpublickey value;
    int code = xrtSshPublicKeyRead(blob, &value);
    if (code == XSSH_OK) {
        *result = xl6SshKeyView(input, value);
    }
    return code;
}

static inline int xl6SshPublicKeyReadAll(const void* input, size_t length, XL6SshPublicKeyView* result)
{
    return xl6SshPublicKeyRead(input, length, NULL, result);
}

static inline int xl6SshSignatureRead(const void* input, size_t length, const XL6SshRange* range,
                                         XL6SshSignatureView* result)
{
    xbytesview blob;
    *result = (XL6SshSignatureView){0};
    if (!xl6SshMessagePayload(input, length, range, &blob)) return XSSH_ERROR_ARGUMENT;
    xsshsignature value;
    int code = xrtSshSignatureRead(blob, &value);
    if (code == XSSH_OK) {
        result->Algorithm = xl6SshMessageRange(input, value.Algorithm.Data, value.Algorithm.Size);
        result->Signature = xl6SshMessageRange(input, value.Signature.Data, value.Signature.Size);
    }
    return code;
}

static inline int xl6SshSignatureReadAll(const void* input, size_t length, XL6SshSignatureView* result)
{
    return xl6SshSignatureRead(input, length, NULL, result);
}

static inline int xl6SshEd25519PublicKeyRead(const void* input, size_t length, const XL6SshRange* range,
                                         XL6SshRange* result)
{
    xbytesview blob;
    *result = (XL6SshRange){0};
    if (!xl6SshMessagePayload(input, length, range, &blob)) return XSSH_ERROR_ARGUMENT;
    xbytesview value;
    int code = xrtSshEd25519PublicKeyRead(blob, &value);
    if (code == XSSH_OK) {
        *result = xl6SshMessageRange(input, value.Data, value.Size);
    }
    return code;
}

static inline int xl6SshEd25519PublicKeyReadAll(const void* input, size_t length, XL6SshRange* result)
{
    return xl6SshEd25519PublicKeyRead(input, length, NULL, result);
}

static inline int xl6SshEd25519SignatureRead(const void* input, size_t length, const XL6SshRange* range,
                                         XL6SshRange* result)
{
    xbytesview blob;
    *result = (XL6SshRange){0};
    if (!xl6SshMessagePayload(input, length, range, &blob)) return XSSH_ERROR_ARGUMENT;
    xbytesview value;
    int code = xrtSshEd25519SignatureRead(blob, &value);
    if (code == XSSH_OK) {
        *result = xl6SshMessageRange(input, value.Data, value.Size);
    }
    return code;
}

static inline int xl6SshEd25519SignatureReadAll(const void* input, size_t length, XL6SshRange* result)
{
    return xl6SshEd25519SignatureRead(input, length, NULL, result);
}

static inline int xl6SshSignatureWrite(void* output, size_t capacity, xstrview algorithm, xbytesview data,
                                          size_t size, size_t* next)
{
    xsshwriter writer = {output, capacity, size};
    int code = xrtSshSignatureWrite(&writer, algorithm, data);
    *next = writer.Size;
    return code;
}

static inline int xl6SshEd25519PublicKeyWrite(void* output, size_t capacity, xbytesview data,
                                          size_t size, size_t* next)
{
    xsshwriter writer = {output, capacity, size};
    int code = xrtSshEd25519PublicKeyWrite(&writer, data);
    *next = writer.Size;
    return code;
}

static inline int xl6SshEd25519SignatureWrite(void* output, size_t capacity, xbytesview data,
                                          size_t size, size_t* next)
{
    xsshwriter writer = {output, capacity, size};
    int code = xrtSshEd25519SignatureWrite(&writer, data);
    *next = writer.Size;
    return code;
}

/* Verification mismatch is represented by the SSH status. Consume only the
 * corresponding diagnostic, preserving a caller's pre-existing error. */
static inline int xl6SshEd25519HostKeyVerify(xbytesview key, xbytesview signature, xbytesview message)
{
    xerror* prior = xrtTakeError();
    int code = xrtSshEd25519HostKeyVerify(key, signature, message);
    const xerror* error = xrtGetError();
    if (prior) {
        xrtSetErrorTake(prior);
    } else if (code == XSSH_ERROR_AUTHENTICATION && error &&
               ((xrtErrorKind(error) == XERR_PROTOCOL &&
                 xrtErrorFind(error, "xrt.crypto", XCRYPTO_ERROR_SIGNATURE) == error) ||
                (xrtErrorKind(error) == XERR_VALUE &&
                 xrtErrorFind(error, "xrt.crypto", XCRYPTO_ERROR_KEY) == error))) {
        xrtClearError();
    }
    return code;
}

static inline int xl6SshPublicKeyLineRead(xstrview line, XL6SshPublicKeyLine* result)
{
    xsshopensshkeyline value;
    *result = (XL6SshPublicKeyLine){0};
    int code = xrtSshPublicKeyLineRead(line, &value);
    if (code == XSSH_OK) {
        result->Options = xl6SshTextRange(line, value.Options);
        result->Algorithm = xl6SshTextRange(line, value.Algorithm);
        result->Base64 = xl6SshTextRange(line, value.Base64);
        result->Comment = xl6SshTextRange(line, value.Comment);
        result->BlobSize = value.BlobSize;
    }
    return code;
}

static inline bool xl6SshKeyLineFields(xstrview line, const XL6SshPublicKeyLine* fields, xsshopensshkeyline* value)
{
    value->BlobSize = fields->BlobSize;
    return xl6SshTextField(line, fields->Options, &value->Options) &&
           xl6SshTextField(line, fields->Algorithm, &value->Algorithm) &&
           xl6SshTextField(line, fields->Base64, &value->Base64) &&
           xl6SshTextField(line, fields->Comment, &value->Comment);
}

static inline int xl6SshPublicKeyLineDecode(xstrview line, const XL6SshPublicKeyLine* fields,
                                            void* output, size_t capacity, XL6SshPublicKeyView* result)
{
    xsshopensshkeyline value;
    xsshpublickey key;
    *result = (XL6SshPublicKeyView){0};
    if (!xl6SshKeyLineFields(line, fields, &value)) return XSSH_ERROR_ARGUMENT;
    int code = xrtSshPublicKeyLineDecode(&value, output, capacity, &key);
    if (code == XSSH_OK) *result = xl6SshKeyView(output, key);
    return code;
}

static inline int xl6SshPublicKeyLineMatch(xstrview line, const XL6SshPublicKeyLine* fields,
                                           const void* blob, size_t length, bool* match)
{
    xsshopensshkeyline value;
    *match = false;
    if (!xl6SshKeyLineFields(line, fields, &value)) return XSSH_ERROR_ARGUMENT;
    return xrtSshPublicKeyLineMatch(&value, (xbytesview){blob, length}, match);
}

static inline int xl6SshHostKeyDigestSha256(const void* blob, size_t length, void* output, size_t capacity)
{
    if (capacity < XSSH_FINGERPRINT_SHA256_SIZE) return XSSH_ERROR_SPACE;
    return xrtSshHostKeyDigestSha256((xbytesview){blob, length}, output);
}

static inline int xl6SshHostKeyFingerprintSha256(const void* blob, size_t length, void* output,
                                                 size_t capacity, size_t* written)
{
    *written = 0;
    if (!capacity) return XSSH_ERROR_SPACE;
    return xrtSshHostKeyFingerprintSha256((xbytesview){blob, length}, output, capacity, written);
}

static inline int xl6SshHostKeyFingerprintSha256Size(const void* blob, size_t length, size_t* required)
{
    *required = 0;
    return xrtSshHostKeyFingerprintSha256((xbytesview){blob, length}, NULL, 0, required);
}

#endif
