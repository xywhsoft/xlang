"""Verify SSH method message projections and bounded calls to the pinned XRT APIs."""


HEADER = "xlang_xssh_kex_method.h"
INPUT = '@c_span({},"const void*","size_t")'
OUTPUT = '@c_span({},"void*","size_t")'
VIEWS = '@c_bytes_view({})'
ATTRS = f'@header("{HEADER}") @no_raise'


def kex_method(items):
    groups = ("KEX_ECDH", "KEX_SHA256", "KEX_CURVE25519", "KEX_CURVE25519_RANDOM")
    guards = {f"if defined(XSSH_FEATURE_{key})" for key in groups}
    return {name: rows for name, rows in items.items()
            if guards.intersection(rows[0]["guards"]) or name == "xsshkextranscript" or name.startswith("xrtSshKexTranscript")}


def views(start, count):
    return " ".join(VIEWS.format(k) for k in range(start, start + count))


def render(table):
    records = kex_method(table["records"])
    definitions = {
        "EcdhInit": ["ClientPublic"],
        "EcdhReply": ["ServerHostKey", "ServerPublic", "Signature"],
        "KexTranscript": ["ClientVersion", "ServerVersion", "ClientKexInit", "ServerKexInit"],
    }
    expected = {f"xssh{k.lower()}": v for k, v in definitions.items()}
    expected["xsshkexhashsha256"] = definitions["KexTranscript"] + [
        "ServerHostKey", "ClientEphemeral", "ServerEphemeral", "SharedSecret"]
    if {k: row["fieldDeclarations"] for k, (row,) in records.items()} != {
            k: ["xbytesview " + name for name in fields] for k, fields in expected.items()}:
        raise ValueError("review XSSH exchange hash or method fields")
    tags = {name: int(row["declaration"].split()[-1].removesuffix("u"))
            for name, (row,) in sorted(kex_method(table["macros"]).items())}
    mapping = {}
    source = [f"export const c_uint {key} = {value}" for key, value in tags.items()] + [""]
    native = ['#ifndef XLANG_XSSH_KEX_METHOD_H', '#define XLANG_XSSH_KEX_METHOD_H', '',
              '#include "xlang_xssh_messages.h"', '']
    for name, fields in definitions.items():
        source.append(f'export extern "XL6Ssh{name}" struct {name} @header("{HEADER}")')
        native.append(f"typedef struct XL6Ssh{name} {{")
        for field in fields:
            source.append("    WireRange " + field)
            native.append("    XL6SshRange " + field + ";")
        source.extend(["end", ""])
        native.extend(["} XL6Ssh" + name + ";", ""])
    source.append("export class KexMethod")

    def method(op, attrs, signature, suffix=""):
        name = "xrtSsh" + op
        symbol = "xl6Ssh" + op + suffix
        line = f'static extern "{symbol}" {ATTRS} {attrs} func {signature}'
        source.append("    " + line)
        mapping.setdefault(name, dict(owner="KexMethod", direct=False, symbol=symbol, overloads=[]))["overloads"].append(line)

    for name, title in (("EcdhInit", "Init"), ("EcdhReply", "Reply")):
        fields = definitions[name]
        args = [f[0].lower() + f[1:] for f in fields]
        values = ", ".join("bytes " + k for k in args)
        params = ", ".join("xbytesview " + k for k in args)
        method(name + "Write", OUTPUT.format(0) + " " + views(1, len(args)) + f" @c_outputs(-1,{3+len(args)})",
               f"write{title}(Buffer output, {values}, c_size size=0) as (c_int, c_size)")
        for buf in ("bytes", "Buffer"):
            method(name + "Read", INPUT.format(0) + ' @c_outputs(-1,2)',
                   f"read{title}({buf} input) as (c_int, {name})", "All")
            method(name + "Read", INPUT.format(0) + ' @c_ref(1) @c_outputs(-1,3)',
                   f"read{title}({buf} input, WireRange range) as (c_int, {name})")
        projections = "\n".join(f"        result->{f} = xl6SshMessageRange(input, value.{f}.Data, value.{f}.Size);"
                                for f in fields)
        native.append(f"""static inline int xl6Ssh{name}Write(void* output, size_t capacity, {params},
                                      size_t size, size_t* next)
{{
    xsshwriter writer = {{output, capacity, size}};
    int code = xrtSsh{name}Write(&writer, {", ".join(args)});
    *next = writer.Size;
    return code;
}}

static inline int xl6Ssh{name}Read(const void* input, size_t length, const XL6SshRange* range,
                                    XL6Ssh{name}* result)
{{
    xbytesview payload;
    xssh{name.lower()} value;
    *result = (XL6Ssh{name}){{0}};
    if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT;
    int code = xrtSsh{name}Read(payload, &value);
    if (code == XSSH_OK) {{
{projections}
    }}
    return code;
}}

static inline int xl6Ssh{name}ReadAll(const void* input, size_t length, XL6Ssh{name}* result)
{{
    return xl6Ssh{name}Read(input, length, NULL, result);
}}
""")
    parts = "bytes clientVersion, bytes serverVersion, bytes clientInit, bytes serverInit"
    method("KexTranscriptInit", views(0, 4), f"validateTranscript({parts}) as c_int")
    method("KexTranscriptMeasure", views(0, 4) + " @c_outputs(-1,4)", f"measureTranscript({parts}) as (c_int, c_size)")
    method("KexTranscriptWrite", OUTPUT.format(0) + " " + views(1, 4) + " @c_outputs(-1,7,8)",
           f"writeTranscript(Buffer output, {parts}, c_size size=0) as (c_int, KexTranscript, c_size)")
    method("Curve25519KeyPair", OUTPUT.format(0) + " " + OUTPUT.format(1),
           "keyPair(Buffer privateKey, Buffer publicKey) as c_int")
    method("Curve25519Public", INPUT.format(0) + " " + OUTPUT.format(1),
           "publicKey(Buffer privateKey, Buffer output) as c_int")
    for buf in ("Buffer", "bytes"):
        method("Curve25519Shared", " ".join([INPUT.format(0), INPUT.format(1), OUTPUT.format(2)]),
               f"shared(Buffer privateKey, {buf} peerPublic, Buffer output) as c_int")
    method("KexHashSha256", " ".join([views(0, 7), INPUT.format(7), OUTPUT.format(8)]),
           f"hashSha256({parts}, bytes hostKey, bytes clientPublic, bytes serverPublic, Buffer sharedSecret, Buffer output) as c_int")
    method("KexDeriveSha256", " ".join([OUTPUT.format(0), INPUT.format(1), views(2, 2)]),
           "deriveSha256(Buffer output, Buffer sharedSecret, bytes exchangeHash, bytes sessionId, c_uchar letter) as c_int")
    source.append(f'    static extern "xrtSecureZero" {ATTRS} {OUTPUT.format(0)} func wipe(Buffer data)')
    source.append("end")
    native.extend([TRANSCRIPT, CURVE, "#endif"])
    if set(mapping) != set(kex_method(table["functions"])) or len(tags) != 6:
        raise ValueError("review XSSH method API")
    return "\n".join(source) + "\n", "\n".join(native) + "\n", mapping, tags


def method_mapping(package, table):
    language, header, mapping, tags = render(table)
    if ((package / "src/kex_method.xl").read_text(encoding="utf8") != language
            or (package / "include" / HEADER).read_text(encoding="utf8") != header):
        raise ValueError("unexpected XSSH method binding")
    return mapping, tags


TRANSCRIPT = """static inline int xl6SshKexTranscriptInit(xbytesview cv, xbytesview sv, xbytesview ci, xbytesview si)
{
    xsshkextranscript value;
    return xrtSshKexTranscriptInit(&value, cv, sv, ci, si);
}

static inline int xl6SshKexTranscriptMeasure(xbytesview cv, xbytesview sv, xbytesview ci, xbytesview si,
                                             size_t* required)
{
    xsshkextranscript transcript = {cv, sv, ci, si};
    *required = 0;
    return xrtSshKexTranscriptMeasure(&transcript, required);
}

static inline int xl6SshKexTranscriptWrite(void* output, size_t capacity, xbytesview cv, xbytesview sv,
                                           xbytesview ci, xbytesview si, size_t size,
                                           XL6SshKexTranscript* result, size_t* next)
{
    xsshwriter writer = {output, capacity, size};
    xsshkextranscript input = {cv, sv, ci, si}, value;
    *result = (XL6SshKexTranscript){0};
    int code = xrtSshKexTranscriptWrite(&writer, &input, &value);
    *next = writer.Size;
    if (code == XSSH_OK) {
        result->ClientVersion = xl6SshMessageRange(output, value.ClientVersion.Data, value.ClientVersion.Size);
        result->ServerVersion = xl6SshMessageRange(output, value.ServerVersion.Data, value.ServerVersion.Size);
        result->ClientKexInit = xl6SshMessageRange(output, value.ClientKexInit.Data, value.ClientKexInit.Size);
        result->ServerKexInit = xl6SshMessageRange(output, value.ServerKexInit.Data, value.ServerKexInit.Size);
    }
    return code;
}
"""

CURVE = """/* Fixed-size native inputs have no length arguments. Check each span before
 * dispatch. Private and shared material stay in caller-owned mutable buffers. */
static inline int xl6SshCurve25519KeyPair(void* secret, size_t privateSize, void* publicKey, size_t publicSize)
{
    if (privateSize < XSSH_CURVE25519_PRIVATE_SIZE || publicSize < XSSH_CURVE25519_PUBLIC_SIZE)
        return XSSH_ERROR_SPACE;
    if (privateSize != XSSH_CURVE25519_PRIVATE_SIZE || publicSize != XSSH_CURVE25519_PUBLIC_SIZE)
        return XSSH_ERROR_ARGUMENT;
    return xrtSshCurve25519KeyPair(secret, publicKey);
}

static inline int xl6SshCurve25519Public(const void* secret, size_t privateSize, void* output, size_t capacity)
{
    if (privateSize != XSSH_CURVE25519_PRIVATE_SIZE) return XSSH_ERROR_ARGUMENT;
    if (capacity < XSSH_CURVE25519_PUBLIC_SIZE) return XSSH_ERROR_SPACE;
    if (capacity != XSSH_CURVE25519_PUBLIC_SIZE) return XSSH_ERROR_ARGUMENT;
    return xrtSshCurve25519Public(secret, output);
}

static inline int xl6SshCurve25519Shared(const void* secret, size_t privateSize,
                                         const void* peer, size_t peerSize, void* output, size_t capacity)
{
    if (privateSize != XSSH_CURVE25519_PRIVATE_SIZE || peerSize != XSSH_CURVE25519_PUBLIC_SIZE)
        return XSSH_ERROR_ARGUMENT;
    if (capacity < XSSH_CURVE25519_SHARED_SIZE) return XSSH_ERROR_SPACE;
    if (capacity != XSSH_CURVE25519_SHARED_SIZE) return XSSH_ERROR_ARGUMENT;
    xerror* prior = xrtTakeError();
    int code = xrtSshCurve25519Shared(secret, peer, output);
    const xerror* error = xrtGetError();
    if (prior) {
        xrtSetErrorTake(prior);
    } else if (code == XSSH_ERROR_PROTOCOL && error && xrtErrorKind(error) == XERR_PROTOCOL &&
               xrtErrorFind(error, "xrt.crypto", XCRYPTO_ERROR_KEY_AGREEMENT) == error) {
        xrtClearError();
    }
    return code;
}

static inline int xl6SshKexHashSha256(xbytesview cv, xbytesview sv, xbytesview ci, xbytesview si,
                                      xbytesview hostKey, xbytesview client, xbytesview server,
                                      const void* shared, size_t length, void* output, size_t capacity)
{
    if (capacity < XSSH_SHA256_SIZE) return XSSH_ERROR_SPACE;
    xsshkexhashsha256 input = {cv, sv, ci, si, hostKey, client, server, {shared, length}};
    return xrtSshKexHashSha256(&input, output);
}

static inline int xl6SshKexDeriveSha256(void* output, size_t length, const void* shared, size_t sharedSize,
                                        xbytesview hash, xbytesview id, uint8 letter)
{
    if (hash.Size != XSSH_SHA256_SIZE || id.Size != XSSH_SHA256_SIZE) return XSSH_ERROR_ARGUMENT;
    return xrtSshKexDeriveSha256(output, length, (xbytesview){shared, sharedSize}, hash.Data, id.Data, letter);
}
"""
