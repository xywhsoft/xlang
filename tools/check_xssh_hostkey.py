"""Audit SSH public key and signature formats, verification and fingerprint projections."""

import json


HEADER = "xlang_xssh_hostkey.h"
ATTRS = f'@header("{HEADER}") @no_raise'
INPUT = '@c_span(0,"const void*","size_t")'
OUTPUT = '@c_span(0,"void*","size_t")'


def hostkey(items):
    groups = ("HOSTKEY", "HOSTKEY_ED25519", "KEY_TEXT", "FINGERPRINT")
    guards = {f"if defined(XSSH_FEATURE_{key})" for key in groups}
    return {name: rows for name, rows in items.items() if guards.intersection(rows[0]["guards"])}


def fields(table):
    records = hostkey(table["records"])
    expected = {
        "xsshpublickey": ["xstrview Algorithm", "xbytesview Parameters"],
        "xsshsignature": ["xstrview Algorithm", "xbytesview Signature"],
        "xsshopensshkeyline": ["xstrview Options", "xstrview Algorithm", "xstrview Base64", "xstrview Comment",
                              "size_t BlobSize"],
    }
    if {k: row["fieldDeclarations"] for k, (row,) in records.items()} != expected:
        raise ValueError("review XSSH host key records")
    return expected


def render(table):
    constants = {}
    source = []
    native = ['#ifndef XLANG_XSSH_HOSTKEY_H', '#define XLANG_XSSH_HOSTKEY_H', '',
              '#include "xlang_xssh_messages.h"', '']
    mapping = {}
    for name, (row,) in sorted(hostkey(table["macros"]).items()):
        value = row["declaration"].split(None, 2)[2]
        constants[name] = json.loads(value.removesuffix("u"))
        kind = "string" if isinstance(constants[name], str) else "c_uint"
        source.append(f"export const {kind} {name} = {json.dumps(constants[name])}")
    source.append("")
    records = fields(table)
    for record, view in (("xsshpublickey", "PublicKeyView"), ("xsshsignature", "SignatureView"),
                         ("xsshopensshkeyline", "PublicKeyLine")):
        source.append(f'export extern "XL6Ssh{view}" struct {view} @header("{HEADER}")')
        native.append(f"typedef struct XL6Ssh{view} {{")
        for item in records[record]:
            kind, field = item.split()
            source.append(f"    {'c_size' if kind == 'size_t' else 'WireRange'} {field}")
            native.append(f"    {'size_t' if kind == 'size_t' else 'XL6SshRange'} {field};")
        source.extend(["end", ""])
        native.extend(["} XL6Ssh" + view + ";", ""])
    source.append("export class HostKey")

    def method(op, attrs, signature, suffix=""):
        name = "xrtSsh" + op
        symbol = "xl6Ssh" + op + suffix
        line = f'static extern "{symbol}" {ATTRS} {attrs} func {signature}'
        source.append("    " + line)
        mapping.setdefault(name, dict(owner="HostKey", direct=False, symbol=symbol, overloads=[]))["overloads"].append(line)

    native.append("""/* Optional text fields may be NULL. No pointer escapes the call. */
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
""")
    for stem, view, kind in (("PublicKey", "PublicKeyView", "xsshpublickey"),
                             ("Signature", "SignatureView", "xsshsignature"),
                             ("Ed25519PublicKey", "WireRange", "xbytesview"),
                             ("Ed25519Signature", "WireRange", "xbytesview")):
        op = stem + "Read"
        result = "XL6SshRange" if view == "WireRange" else "XL6Ssh" + view
        if kind == "xsshpublickey":
            project = "*result = xl6SshKeyView(input, value);"
        elif kind == "xsshsignature":
            project = """result->Algorithm = xl6SshMessageRange(input, value.Algorithm.Data, value.Algorithm.Size);
        result->Signature = xl6SshMessageRange(input, value.Signature.Data, value.Signature.Size);"""
        else:
            project = "*result = xl6SshMessageRange(input, value.Data, value.Size);"
        native.append(f"""static inline int xl6Ssh{op}(const void* input, size_t length, const XL6SshRange* range,
                                         {result}* result)
{{
    xbytesview blob;
    *result = ({result}){{0}};
    if (!xl6SshMessagePayload(input, length, range, &blob)) return XSSH_ERROR_ARGUMENT;
    {kind} value;
    int code = xrtSsh{op}(blob, &value);
    if (code == XSSH_OK) {{
        {project}
    }}
    return code;
}}

static inline int xl6Ssh{op}All(const void* input, size_t length, {result}* result)
{{
    return xl6Ssh{op}(input, length, NULL, result);
}}
""")
        for buf in ("bytes", "Buffer"):
            method(op, INPUT + ' @c_outputs(-1,2)', f'read{stem}({buf} input) as (c_int, {view})', "All")
            method(op, INPUT + ' @c_ref(1) @c_outputs(-1,3)',
                   f'read{stem}({buf} input, WireRange range) as (c_int, {view})')
    for stem in ("Signature", "Ed25519PublicKey", "Ed25519Signature"):
        op = stem + "Write"
        generic = stem == "Signature"
        parameters = "xstrview algorithm, " if generic else ""
        arguments = "algorithm, " if generic else ""
        native.append(f"""static inline int xl6Ssh{op}(void* output, size_t capacity, {parameters}xbytesview data,
                                          size_t size, size_t* next)
{{
    xsshwriter writer = {{output, capacity, size}};
    int code = xrtSsh{op}(&writer, {arguments}data);
    *next = writer.Size;
    return code;
}}
""")
        attrs = ' @c_text_view(1) @c_bytes_view(2) @c_outputs(-1,5)' if generic else ' @c_bytes_view(1) @c_outputs(-1,4)'
        args = "string algorithm, " if generic else ""
        method(op, OUTPUT + attrs, f'write{stem}(Buffer output, {args}bytes data, c_size size=0) as (c_int, c_size)')
    method("Ed25519HostKeyVerify", '@c_bytes_view(0) @c_bytes_view(1) @c_bytes_view(2)',
           'verifyEd25519(bytes keyBlob, bytes signatureBlob, bytes message) as c_int')
    method("PublicKeyLineRead", '@c_text_view(0) @c_outputs(-1,1)', 'readLine(string line) as (c_int, PublicKeyLine)')
    method("PublicKeyLineDecode", '@c_text_view(0) @c_ref(1) @c_span(2,"void*","size_t") @c_outputs(-1,4)',
           'decodeLine(string line, PublicKeyLine fields, Buffer output) as (c_int, PublicKeyView)')
    for buf in ("bytes", "Buffer"):
        method("PublicKeyLineMatch", '@c_text_view(0) @c_ref(1) @c_span(2,"const void*","size_t") @c_outputs(-1,4)',
               f'matchLine(string line, PublicKeyLine fields, {buf} blob) as (c_int, bool)')
        method("HostKeyDigestSha256", INPUT + ' @c_span(1,"void*","size_t")',
               f'digestSha256({buf} blob, Buffer output) as c_int')
        method("HostKeyFingerprintSha256", INPUT + ' @c_span(1,"void*","size_t") @c_outputs(-1,4)',
               f'fingerprintSha256({buf} blob, Buffer output) as (c_int, c_size)')
        method("HostKeyFingerprintSha256", INPUT + ' @c_outputs(-1,2)',
               f'fingerprintSizeSha256({buf} blob) as (c_int, c_size)', "Size")
    source.append("end")
    native.extend([LINE_AND_DIGEST, "#endif"])
    if set(mapping) != set(hostkey(table["functions"])) or len(constants) != 4:
        raise ValueError("review XSSH host key surface")
    return "\n".join(source) + "\n", "\n".join(native) + "\n", mapping, constants


def hostkey_mapping(package, table):
    language, header, mapping, constants = render(table)
    if ((package / "src/hostkey.xl").read_text(encoding="utf8") != language
            or (package / "include" / HEADER).read_text(encoding="utf8") != header):
        raise ValueError("unexpected XSSH public key or fingerprint binding")
    return mapping, constants


LINE_AND_DIGEST = """/* Verification mismatch is represented by the SSH status. Consume only the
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
"""
