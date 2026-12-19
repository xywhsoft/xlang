"""Check known_hosts line views, bounded output and whole-source trust decisions."""

import json


HEADER = "xlang_xssh_known_hosts.h"
ATTRS = f'@header("{HEADER}") @no_raise'


def known_hosts(items):
    groups = ("KNOWN_HOST", "KNOWN_HOST_HASH", "KNOWN_HOST_DB")
    guards = {f"if defined(XSSH_FEATURE_{key})" for key in groups}
    return {name: rows for name, rows in items.items() if guards.intersection(rows[0]["guards"])}


def constants(table):
    values = {}
    for name, (row,) in known_hosts(table["macros"]).items():
        values[name] = json.loads(row["declaration"].split(None, 2)[2].removesuffix("u"))
    for name, (row,) in known_hosts(table["enumerators"]).items():
        text = row["declaration"].split()[-1]
        values[name] = int(text.removeprefix("UINT32_C(").removesuffix(")"), 0)
    if len(values) != 18 or values.get("XSSH_KNOWN_HOST_DB_STRICT") != 1:
        raise ValueError("review XSSH known host constants and strict default")
    return values


def render(table):
    tags = constants(table)
    source = []
    native = ['#ifndef XLANG_XSSH_KNOWN_HOSTS_H', '#define XLANG_XSSH_KNOWN_HOSTS_H', '',
              '#include "xlang_xssh_hostkey.h"', '']
    mapping = {}
    for name, value in sorted(tags.items()):
        kind = "string" if isinstance(value, str) else "c_uint"
        source.append(f"export const {kind} {name} = {json.dumps(value)}")
    source.append("")
    fields = {
        "Line": ["xstrview Marker", "xsshknownhostmarker MarkerKind", "xstrview Hosts", "xstrview Algorithm",
                 "xstrview Base64", "xstrview Comment", "size_t BlobSize", "bool Hashed"],
        "Db": ["xstrview Source", "size_t Position", "size_t LineNumber", "uint32 Flags"],
        "Entry": ["xstrview Source", "size_t LineNumber", "bool Valid", "xsshknownhostline KnownHost"],
        "Check": ["xsshknownhosttrust Trust", "xsshknownhostentry Entry"],
    }
    records = known_hosts(table["records"])
    names = {"xsshknownhost" + name.lower() for name in [*fields, "marker", "match", "dbflag", "trust"]}
    if set(records) != names:
        raise ValueError("review XSSH known host records")
    types = {"xstrview": ("WireRange", "XL6SshRange"), "size_t": ("c_size", "size_t"), "bool": ("bool", "bool"),
             "xsshknownhostmarker": ("c_uint", "uint32"), "xsshknownhosttrust": ("c_uint", "uint32"),
             "uint32": ("c_uint", "uint32"), "xsshknownhostline": ("KnownHostLine", "XL6SshKnownHostLine"),
             "xsshknownhostentry": ("KnownHostEntry", "XL6SshKnownHostEntry")}
    for name, rows in fields.items():
        if records["xsshknownhost" + name.lower()][0]["fieldDeclarations"] != rows:
            raise ValueError("review XSSH known host record " + name)
        view = "KnownHost" + name
        source.append(f'export extern "XL6Ssh{view}" struct {view} @header("{HEADER}")')
        native.append(f"typedef struct XL6Ssh{view} {{")
        for field in rows:
            # A cursor need only remember the source size between calls.
            if name == "Db" and field == "xstrview Source":
                field = "size_t SourceSize"
            kind, key = field.split()
            language_type, c_type = types[kind]
            source.append(f"    {language_type} {key}")
            native.append(f"    {c_type} {key};")
        source.extend(["end", ""])
        native.extend(["} XL6Ssh" + view + ";", ""])
    source.append("export class KnownHosts")

    def method(op, attributes, signature, suffix=""):
        name = "xrtSshKnownHost" + op
        symbol = "xl6SshKnownHost" + op + suffix
        line = f'static extern "{symbol}" {ATTRS} {attributes} func {signature}'
        source.append("    " + line)
        mapping.setdefault(name, dict(owner="KnownHosts", direct=False, symbol=symbol, overloads=[]))["overloads"].append(line)

    text = '@c_text_view(0)'
    fields = text + ' @c_ref(1)'
    output = '@c_span(2,"void*","size_t")'
    method("LineRead", text + ' @c_outputs(-1,1)', 'readLine(string line) as (c_int, KnownHostLine)')
    method("LineDecode", fields + ' ' + output + ' @c_outputs(-1,4)',
           'decodeLine(string source, KnownHostLine fields, Buffer output) as (c_int, PublicKeyView)')
    for buf in ("bytes", "Buffer"):
        method("LineKeyMatch", fields + ' @c_span(2,"const void*","size_t") @c_outputs(-1,4)',
               f'matchKey(string source, KnownHostLine fields, {buf} blob) as (c_int, bool)')
    method("PatternsMatch", text + ' @c_text_view(1) @c_outputs(-1,3)',
           'matchPatterns(string patterns, string host, c_uint port=22) as (c_int, c_uint)')
    method("LineMatch", fields + ' @c_text_view(2) @c_outputs(-1,4)',
           'matchLine(string source, KnownHostLine fields, string host, c_uint port=22) as (c_int, c_uint)')
    salted = text + ' @c_bytes_view(2)'
    buffer = salted + ' @c_span(3,"void*","size_t")'
    method("Hash", buffer, 'hash(string host, c_uint port, bytes salt, Buffer output) as c_int')
    method("HashWrite", buffer + ' @c_outputs(-1,5)',
           'writeHash(string host, c_uint port, bytes salt, Buffer output) as (c_int, c_size)')
    method("HashWrite", salted + ' @c_outputs(-1,3)',
           'hashSize(string host, c_uint port, bytes salt) as (c_int, c_size)', "Size")
    method("HashMatch", text + ' @c_text_view(1) @c_outputs(-1,3)',
           'matchHash(string token, string host, c_uint port=22) as (c_int, bool)')
    method("LineHashMatch", fields + ' @c_text_view(2) @c_outputs(-1,4)',
           'matchHashedLine(string source, KnownHostLine fields, string host, c_uint port=22) as (c_int, bool)')
    method("DbInit", text + ' @c_outputs(-1,2)', 'init(string source, c_uint flags=1) as (c_int, KnownHostDb)')
    method("DbNext", fields + ' @c_outputs(-1,2,3)',
           'next(string source, KnownHostDb cursor) as (c_int, KnownHostDb, KnownHostEntry)')
    for buf in ("bytes", "Buffer"):
        method("DbCheck", text + ' @c_text_view(1) @c_span(3,"const void*","size_t") @c_outputs(-1,6)',
               f'check(string source, string host, c_uint port, {buf} blob, c_uint flags=1) as (c_int, KnownHostCheck)')
    if set(mapping) != set(known_hosts(table["functions"])):
        raise ValueError("review XSSH known host functions")
    source.append("end")
    native.extend([LINE, HASH, DATABASE, "#endif"])
    return "\n".join(source) + "\n", "\n".join(native) + "\n", mapping, tags


def known_host_mapping(package, table):
    language, header, mapping, tags = render(table)
    if ((package / "src/known_hosts.xl").read_text(encoding="utf8") != language
            or (package / "include" / HEADER).read_text(encoding="utf8") != header):
        raise ValueError("unexpected XSSH known host binding")
    return mapping, tags


LINE = """/* All text offsets, including fields inside a database entry, are absolute
 * byte ranges in the caller's original source. */
static inline XL6SshKnownHostLine xl6SshKnownHostFields(xstrview source, const xsshknownhostline* value)
{
    return (XL6SshKnownHostLine){
        xl6SshTextRange(source, value->Marker), (uint32)value->MarkerKind,
        xl6SshTextRange(source, value->Hosts), xl6SshTextRange(source, value->Algorithm),
        xl6SshTextRange(source, value->Base64), xl6SshTextRange(source, value->Comment),
        value->BlobSize, value->Hashed
    };
}

static inline bool xl6SshKnownHostRebase(xstrview source, const XL6SshKnownHostLine* fields,
                                          xsshknownhostline* value)
{
    if (fields->MarkerKind > XSSH_KNOWN_HOST_MARKER_UNKNOWN) return false;
    value->MarkerKind = (xsshknownhostmarker)fields->MarkerKind;
    value->Hashed = fields->Hashed;
    value->BlobSize = fields->BlobSize;
    return xl6SshTextField(source, fields->Marker, &value->Marker) &&
           xl6SshTextField(source, fields->Hosts, &value->Hosts) &&
           xl6SshTextField(source, fields->Algorithm, &value->Algorithm) &&
           xl6SshTextField(source, fields->Base64, &value->Base64) &&
           xl6SshTextField(source, fields->Comment, &value->Comment);
}

static inline int xl6SshKnownHostLineRead(xstrview line, XL6SshKnownHostLine* result)
{
    xsshknownhostline value;
    int code = xrtSshKnownHostLineRead(line, &value);
    *result = code == XSSH_OK ? xl6SshKnownHostFields(line, &value) : (XL6SshKnownHostLine){0};
    return code;
}

static inline int xl6SshKnownHostLineDecode(xstrview source, const XL6SshKnownHostLine* fields,
                                            void* output, size_t capacity, XL6SshPublicKeyView* result)
{
    xsshknownhostline value;
    xsshpublickey key;
    *result = (XL6SshPublicKeyView){0};
    if (!xl6SshKnownHostRebase(source, fields, &value)) return XSSH_ERROR_ARGUMENT;
    int code = xrtSshKnownHostLineDecode(&value, output, capacity, &key);
    if (code == XSSH_OK) *result = xl6SshKeyView(output, key);
    return code;
}

static inline int xl6SshKnownHostLineKeyMatch(xstrview source, const XL6SshKnownHostLine* fields,
                                              const void* blob, size_t length, bool* match)
{
    xsshknownhostline value;
    *match = false;
    if (!xl6SshKnownHostRebase(source, fields, &value)) return XSSH_ERROR_ARGUMENT;
    return xrtSshKnownHostLineKeyMatch(&value, (xbytesview){blob, length}, match);
}

static inline int xl6SshKnownHostPatternsMatch(xstrview patterns, xstrview host, uint32 port, uint32* match)
{
    xsshknownhostmatch result = XSSH_KNOWN_HOST_NO_MATCH;
    int code = xrtSshKnownHostPatternsMatch(patterns, host, port, &result);
    *match = (uint32)result;
    return code;
}

static inline int xl6SshKnownHostLineMatch(xstrview source, const XL6SshKnownHostLine* fields,
                                           xstrview host, uint32 port, uint32* match)
{
    xsshknownhostline value;
    xsshknownhostmatch result = XSSH_KNOWN_HOST_NO_MATCH;
    *match = XSSH_KNOWN_HOST_NO_MATCH;
    if (!xl6SshKnownHostRebase(source, fields, &value)) return XSSH_ERROR_ARGUMENT;
    int code = xrtSshKnownHostLineMatch(&value, host, port, &result);
    *match = (uint32)result;
    return code;
}
"""

HASH = """static inline int xl6SshKnownHostHash(xstrview host, uint32 port, xbytesview salt, void* output, size_t capacity)
{
    if (capacity < XSSH_KNOWN_HOST_HASH_SIZE) return XSSH_ERROR_SPACE;
    return xrtSshKnownHostHash(host, port, salt, output);
}

static inline int xl6SshKnownHostHashWrite(xstrview host, uint32 port, xbytesview salt,
                                           void* output, size_t capacity, size_t* written)
{
    *written = 0;
    if (!capacity) return XSSH_ERROR_SPACE;
    return xrtSshKnownHostHashWrite(host, port, salt, output, capacity, written);
}

static inline int xl6SshKnownHostHashWriteSize(xstrview host, uint32 port, xbytesview salt, size_t* required)
{
    *required = 0;
    return xrtSshKnownHostHashWrite(host, port, salt, NULL, 0, required);
}

static inline int xl6SshKnownHostHashMatch(xstrview token, xstrview host, uint32 port, bool* match)
{
    *match = false;
    return xrtSshKnownHostHashMatch(token, host, port, match);
}

static inline int xl6SshKnownHostLineHashMatch(xstrview source, const XL6SshKnownHostLine* fields,
                                               xstrview host, uint32 port, bool* match)
{
    xsshknownhostline value;
    *match = false;
    if (!xl6SshKnownHostRebase(source, fields, &value)) return XSSH_ERROR_ARGUMENT;
    return xrtSshKnownHostLineHashMatch(&value, host, port, match);
}
"""

DATABASE = """static inline XL6SshKnownHostEntry xl6SshKnownHostEntryView(xstrview source, const xsshknownhostentry* entry)
{
    XL6SshKnownHostEntry view = {0};
    view.Source = xl6SshTextRange(source, entry->Source);
    view.LineNumber = entry->LineNumber;
    view.Valid = entry->Valid;
    if (entry->Valid) view.KnownHost = xl6SshKnownHostFields(source, &entry->KnownHost);
    return view;
}

static inline int xl6SshKnownHostDbInit(xstrview source, uint32 flags, XL6SshKnownHostDb* result)
{
    xsshknownhostdb cursor;
    *result = (XL6SshKnownHostDb){0};
    int code = xrtSshKnownHostDbInit(&cursor, source, flags);
    if (code == XSSH_OK)
        *result = (XL6SshKnownHostDb){source.Size, cursor.Position, cursor.LineNumber, cursor.Flags};
    return code;
}

static inline int xl6SshKnownHostDbNext(xstrview source, const XL6SshKnownHostDb* state,
                                        XL6SshKnownHostDb* next, XL6SshKnownHostEntry* result)
{
    *next = *state;
    *result = (XL6SshKnownHostEntry){0};
    if (source.Size != state->SourceSize) return XSSH_ERROR_ARGUMENT;
    xsshknownhostdb cursor = {source, state->Position, state->LineNumber, state->Flags};
    xsshknownhostentry entry;
    int code = xrtSshKnownHostDbNext(&cursor, &entry);
    if (code == XSSH_OK || code == XSSH_NEED_MORE) {
        next->Position = cursor.Position;
        next->LineNumber = cursor.LineNumber;
    }
    if (code == XSSH_OK) *result = xl6SshKnownHostEntryView(source, &entry);
    return code;
}

/* Trust decisions always scan the complete source, never projected line
 * fields or a caller-controlled cursor. Failed checks default to INVALID. */
static inline int xl6SshKnownHostDbCheck(xstrview source, xstrview host, uint32 port, const void* blob,
                                         size_t length, uint32 flags, XL6SshKnownHostCheck* result)
{
    xsshknownhostcheck value;
    *result = (XL6SshKnownHostCheck){.Trust = XSSH_KNOWN_HOST_TRUST_INVALID};
    int code = xrtSshKnownHostDbCheck(source, host, port, (xbytesview){blob, length}, flags, &value);
    if (code == XSSH_OK) {
        result->Trust = (uint32)value.Trust;
        result->Entry = xl6SshKnownHostEntryView(source, &value.Entry);
    }
    return code;
}
"""
