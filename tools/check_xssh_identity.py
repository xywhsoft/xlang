"""Audit the OpenSSH container and Ed25519 adapter, including mutable-only inputs."""

import json


HEADER = "xlang_xssh_identity.h"
INPUT = '@c_span(0,"const void*","size_t")'
OUTPUT = '@c_span(1,"void*","size_t")'
IDENTITY = INPUT + ' @c_ref(1) @c_bytes_view(2) @c_span(3,"void*","size_t")'


def identity(items):
    guards = {f"if defined(XSSH_FEATURE_PRIVATE_KEY{x})" for x in ("", "_PEM", "_ED25519")}
    return {name: rows for name, rows in items.items() if guards.intersection(rows[0]["guards"])}


def render(table):
    records = {
        "xsshopensshprivatekey": "xbytesview Blob, xstrview Cipher, xstrview Kdf, xbytesview KdfOptions, "
                                "uint32 KeyCount, xbytesview PublicKeys, xbytesview PrivateList",
        "xsshprivatekeypublics": "xsshreader Reader, uint32 Remaining",
        "xsshed25519identity": "xbytesview PublicKeyBlob, xbytesview Seed, xbytesview PublicKey, xbytesview Comment",
    }
    if records != {name: ", ".join(row["fieldDeclarations"]) for name, (row,) in identity(table["records"]).items()}:
        raise ValueError("review SSH private key record fields")
    constants, mapping, source = {}, {}, []
    for name, (row,) in sorted(identity(table["macros"]).items()):
        constants[name] = json.loads(row["declaration"].split(None, 2)[2].removesuffix("u"))
        kind = "string" if isinstance(constants[name], str) else "c_uint"
        source.append(f"export const {kind} {name} = {json.dumps(constants[name])}")
    native = ["#ifndef XLANG_XSSH_IDENTITY_H", "#define XLANG_XSSH_IDENTITY_H", "",
              '#include "xlang_xssh_messages.h"', ""]
    for record, view in zip(records, ("PrivateKeyView", "PrivatePublicCursor", "Ed25519IdentityView")):
        fields = records[record].replace("xsshreader Reader", "xbytesview Source, size_t Position")
        source.extend(["", f'export extern "XL6Ssh{view}" struct {view} @header("{HEADER}")'])
        native.append(f"typedef struct XL6Ssh{view} {{")
        for item in fields.split(", "):
            kind, field = item.split()
            lang, c = {"uint32": ("c_uint", kind), "size_t": ("c_size", kind)}.get(kind, ("WireRange", "XL6SshRange"))
            source.append(f"    {lang} {field}")
            native.append(f"    {c} {field};")
        source.append("end")
        native.extend([f"}} XL6Ssh{view};", ""])
    source.extend(["", "export class PrivateKey"])

    def method(op, attrs, signature, suffix=""):
        name = "xrtSshPrivateKey" + op
        symbol = "xl6SshPrivateKey" + op + suffix
        line = f'static extern "{symbol}" @header("{HEADER}") @no_raise {attrs} func {signature}'
        source.append("    " + line)
        mapping.setdefault(name, dict(owner="PrivateKey", direct=False, symbol=symbol, overloads=[]))["overloads"].append(line)

    method("Read", INPUT + " @c_outputs(-1,2)", "read(Buffer input) as (c_int, PrivateKeyView)", "All")
    for op, signature in (
        ("Read", "read(Buffer input, WireRange blob) as (c_int, PrivateKeyView)"),
        ("IsEncrypted", "isEncrypted(Buffer input, WireRange blob) as (c_int, bool)"),
        ("PublicsInit", "publics(Buffer input, WireRange blob) as (c_int, PrivatePublicCursor)"),
        ("Ed25519Read", "readEd25519(Buffer input, WireRange blob) as (c_int, Ed25519IdentityView)"),
    ):
        method(op, INPUT + " @c_ref(1) @c_outputs(-1,3)", signature)
    method("PublicsNext", INPUT + " @c_ref(1) @c_outputs(-1,3,4)",
           "nextPublic(Buffer input, PrivatePublicCursor cursor) as (c_int, PrivatePublicCursor, WireRange)")
    method("PemRead", INPUT + " @c_outputs(-1,2)", "pemSize(Buffer text) as (c_int, c_size)", "Size")
    method("PemRead", INPUT + " " + OUTPUT + " @c_outputs(-1,4)",
           "readPem(Buffer text, Buffer binary) as (c_int, PrivateKeyView)")
    args = "(Buffer input, Ed25519IdentityView key, bytes message, Buffer output)"
    method("Ed25519Sign", IDENTITY, "signEd25519" + args + " as c_int")
    method("Ed25519SignatureWrite", IDENTITY + " @c_outputs(-1,6)", "writeEd25519Signature" + args + " as (c_int, c_size)")
    source.append("end")
    if set(mapping) != set(identity(table["functions"])) or len(constants) != 4:
        raise ValueError("review SSH private key methods and constants")
    return "\n".join(source) + "\n", "\n".join(native) + "\n" + BODY, mapping, constants


def identity_mapping(package, table):
    language, header, mapping, constants = render(table)
    if (package / "src/identity.xl").read_text(encoding="utf8") != language:
        raise ValueError("unexpected SSH private key declarations")
    if (package / "include" / HEADER).read_text(encoding="utf8") != header:
        raise ValueError("unexpected SSH private key adapter")
    return mapping, constants


BODY = """/* Return absolute ranges in the caller's mutable buffer. Do not retain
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
"""
