"""Render XSSH KEXINIT message bindings from the pinned list and selection records."""

import json


HEADER = "xlang_xssh_kexinit.h"
ATTRS = f'@header("{HEADER}") @no_raise'
RANGE = ' @c_ref({})'
SPAN = ' @c_span({},"const void*","size_t")'
PROPOSAL = "XL6SshKexProposal"
SELECTION = "XL6SshKexSelection"


def kexinit(items):
    guards = {"if defined(XSSH_FEATURE_KEXINIT)", "if defined(XSSH_FEATURE_KEXINIT_RANDOM)"}
    return {name: rows for name, rows in items.items() if guards.intersection(rows[0]["guards"])}


def kex_constants(table):
    result = {}
    for name, (row,) in kexinit(table["enumerators"]).items():
        result[name] = int(row["declaration"].split()[-1])
    literals = {}
    for name, (row,) in kexinit(table["macros"]).items():
        value = row["declaration"].split(None, 2)[2]
        if value.removesuffix("u").isdigit():
            result[name] = int(value.removesuffix("u"))
        elif value.startswith('"'):
            result[name] = json.loads(value)
        else:
            literals[name] = value.split()
    for name, parts in literals.items():
        result[name] = "".join(json.loads(part) if part.startswith('"') else result[part] for part in parts)
    return result


def fields(table):
    records = kexinit(table["records"])
    if set(records) != {"xsshrole", "xsshkexinit", "xsshkexinitconfig", "xsshkexfeatures", "xsshkexnegotiation"}:
        raise ValueError("review XSSH KEXINIT records")

    def record(name):
        return records["xsshkex" + name][0]["fieldDeclarations"]

    names = record("init")[1:-1]
    choices = record("negotiation")
    if (len(names) != 10 or len(choices) != 8 or any(not f.startswith("xstrview ") for f in names + choices)
            or record("init") != ["xbytesview Cookie", *names, "bool FirstKexPacketFollows"]
            or record("initconfig") != ["xsshrole Role", "bool Initial", *names, "bool FirstKexPacketFollows"]
            or record("features") != ["bool AcceptExtInfo", "bool SendExtInfo", "bool Strict"]):
        raise ValueError("review XSSH KEXINIT list layout")
    return [item.split()[1] for item in names], [item.split()[1] for item in choices]


def writers(names, secure, custom):
    name = "KexInitWrite" + ("Secure" if secure else "")
    symbol = "xl6Ssh" + name + ("Custom" if custom else "")
    method = "write" + ("Secure" if secure else "") + ("Custom" if custom else "")
    params = ["void* output", "size_t capacity"]
    args = ["Buffer output"]
    attrs = ' @c_span(0,"void*","size_t")'
    if not secure:
        params.append("xbytesview cookie")
        args.append("bytes cookie")
        attrs += " @c_bytes_view(1)"
    params += ["uint32 role", "bool initial"]
    args += ["c_uint role", "bool initial" if custom else "bool initial=true"]
    code = ["    xsshkexinitconfig config;", "    *next = size;"]
    if custom:
        code += ["    config = (xsshkexinitconfig){0};", "    config.Role = (xsshrole)role;",
                 "    config.Initial = initial;"]
        for field in names:
            key = field[:1].lower() + field[1:]
            params.append("xstrview " + key)
            attrs += f" @c_text_view({len(args)})"
            args.append("string " + key + ('=""' if field.startswith("Languages") else ''))
            code.append(f"    config.{field} = {key};")
        params.append("bool follows")
        args.append("bool follows=false")
        code.append("    config.FirstKexPacketFollows = follows;")
    else:
        code.append("    if (!xrtSshKexInitConfigInit(&config, (xsshrole)role, initial)) return XSSH_ERROR_ARGUMENT;")
    params.extend(["size_t size", "size_t* next"])
    args.append("c_size size=0")
    cookie = "" if secure else "cookie, "
    code += ["    xsshwriter writer = {output, capacity, size};",
             f"    int code = xrtSsh{name}(&writer, {cookie}&config);", "    *next = writer.Size;", "    return code;"]
    attrs += f" @c_outputs(-1,{len(params)-1})"
    signature = f'static extern "{symbol}" {ATTRS}{attrs} func {method}({", ".join(args)}) as (c_int, c_size)'
    prototype = f"static inline int {symbol}(" + ",\n    ".join(params) + ")"
    return "\n".join([prototype, "{", *code, "}"]), signature


def projection(fields, native, name, follows=False):
    members = [("XL6SshRange", "WireRange", field) for field in fields]
    if follows:
        members.append(("bool", "bool", "FirstKexPacketFollows"))
    header = [f"typedef struct {native} {{", *(f"    {t} {field};" for t, _, field in members), f"}} {native};"]
    language = [f'export extern "{native}" struct {name} @header("{HEADER}")',
                *(f"    {t} {field}" for _, t, field in members), "end"]
    return "\n".join(header), "\n".join(language)


def reader(names):
    copy = "\n".join(f"    result->{key} = xl6SshMessageRange(input, value.{key}.Data, value.{key}.Size);"
                     for key in ["Cookie", *names])
    code = f"""static inline int xl6SshKexInitRead(const void* input, size_t length, const XL6SshRange* range,
                                    XL6SshKexProposal* result)
{{
    *result = (XL6SshKexProposal){{0}};
    xsshkexinit value;
    int code = xl6SshKexParse(input, length, range, &value);
    if (code != XSSH_OK) return code;
{copy}
    result->FirstKexPacketFollows = value.FirstKexPacketFollows;
    return XSSH_OK;
}}

static inline int xl6SshKexInitReadAll(const void* input, size_t length, XL6SshKexProposal* result)
{{
    return xl6SshKexInitRead(input, length, NULL, result);
}}"""
    lines = []
    for kind in ("bytes", "Buffer"):
        for suffix, ref, tail, index in (("All", "", "", 2), ("", RANGE.format(1), ", WireRange range", 3)):
            lines.append(f'static extern "xl6SshKexInitRead{suffix}" {ATTRS}{SPAN.format(0)}{ref} '
                         f'@c_outputs(-1,{index}) func read({kind} input{tail}) as (c_int, KexProposal)')
    return code, lines


def pairs(operation, choices):
    native, language = {"Negotiate": (SELECTION, "KexSelection"), "Features": ("xsshkexfeatures", "KexFeatures"),
                        "GuessSkip": ("bool", "bool")}[operation]
    method = operation[:1].lower() + operation[1:]
    symbol = "xl6SshKex" + operation
    args, call, xl = "", "", ""
    extra = 0
    code = [f"    *result = ({native}){{0}};"]
    if operation != "Negotiate":
        args, call, xl = ", uint32 role", ", role", ", c_uint role"
        extra = 1
        code.append("    if (role != XSSH_ROLE_CLIENT && role != XSSH_ROLE_SERVER) return XSSH_ERROR_ARGUMENT;")
    code.extend(["    xsshkexinit left, right;",
                 "    int code = xl6SshKexParse(client, clientSize, clientRange, &left);",
                 "    if (code != XSSH_OK) return code;",
                 "    code = xl6SshKexParse(server, serverSize, serverRange, &right);",
                 "    if (code != XSSH_OK) return code;"])
    if operation == "Features":
        args += ", bool initial"
        call += ", initial"
        xl += ", bool initial=true"
        extra += 1
        code.extend(["    const bool localClient = role == XSSH_ROLE_CLIENT;",
                     "    return xrtSshKexFeatures(localClient ? &left : &right, localClient ? &right : &left,",
                     "                             (xsshrole)role, initial, result);"])
    else:
        code.extend(["    xsshkexnegotiation value;", "    code = xrtSshKexNegotiate(&left, &right, &value);",
                     "    if (code != XSSH_OK) return code;"])
        if operation == "GuessSkip":
            code.append("    return xrtSshKexGuessSkip(role == XSSH_ROLE_CLIENT ? &right : &left, &value, result);")
        else:
            code.append("    /* Matching uses the client list. An unused MAC has no backing bytes. */")
            for name in choices:
                code.append(f"    if (value.{name}.Size)")
                code.append(f"        result->{name} = xl6SshMessageRange(client, value.{name}.Data, value.{name}.Size);")
            code.append("    return XSSH_OK;")
    full = f"{args}, {native}* result"
    header = [f"static inline int {symbol}(",
              "    const void* client, size_t clientSize, const XL6SshRange* clientRange,",
              "    const void* server, size_t serverSize, const XL6SshRange* serverRange" + full + ")",
              "{", *code, "}", "", f"static inline int {symbol}All(",
              "    const void* client, size_t clientSize, const void* server, size_t serverSize" + full + ")", "{",
              f"    return {symbol}(client, clientSize, NULL, server, serverSize, NULL{call}, result);", "}"]
    lines = []
    for kind in ("bytes", "Buffer"):
        for suffix, ref, tail, pos in (("All", SPAN.format(1), f", {kind} server", 4),
                                      ("", RANGE.format(1) + SPAN.format(2) + RANGE.format(3),
                                       f", WireRange clientRange, {kind} server, WireRange serverRange", 6)):
            lines.append(f'static extern "{symbol}{suffix}" {ATTRS}{SPAN.format(0)}{ref} '
                         f'@c_outputs(-1,{pos + extra}) func {method}({kind} client{tail}{xl}) as (c_int, {language})')
    return "\n".join(header), lines


COMMON = """static inline int xl6SshKexParse(const void* input, size_t length, const XL6SshRange* range,
                                 xsshkexinit* result)
{
    xbytesview payload;
    if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT;
    return xrtSshKexInitRead(payload, result);
}

/* XRT defaults are symmetric and do not set language preferences. */
static inline void xl6SshKexDefaults(uint32 role, bool initial, int* code, xstrview* algorithms, xstrview* host,
                                    xstrview* cipher, xstrview* mac, xstrview* compression)
{
    xsshkexinitconfig config = {0};
    bool valid = xrtSshKexInitConfigInit(&config, (xsshrole)role, initial);
    if (!valid) {
        *algorithms = *host = *cipher = *mac = *compression = (xstrview){"", 0};
        *code = XSSH_ERROR_ARGUMENT;
        return;
    }
    *algorithms = config.KexAlgorithms;
    *host = config.ServerHostKeyAlgorithms;
    *cipher = config.EncryptionClientToServer;
    *mac = config.MacClientToServer;
    *compression = config.CompressionClientToServer;
    *code = XSSH_OK;
}"""


def render(table):
    names, choices = fields(table)
    mapping = {}
    methods = []
    constants = kex_constants(table)
    xl = []
    for key, value in sorted(constants.items()):
        kind = "string" if isinstance(value, str) else "c_uint"
        xl.append(f"export const {kind} {key} = {json.dumps(value)}")
    h = ['#ifndef XLANG_XSSH_KEXINIT_H\n#define XLANG_XSSH_KEXINIT_H\n\n#include "xlang_xssh_messages.h"']
    for c, language in (projection(["Cookie", *names], PROPOSAL, "KexProposal", True),
                        projection(choices, SELECTION, "KexSelection")):
        h.append(c)
        xl.extend(["", language])
    xl.extend(["", f'export extern "xsshkexfeatures" struct KexFeatures @header("{HEADER}")',
               "    bool AcceptExtInfo", "    bool SendExtInfo", "    bool Strict", "end"])
    h.append(COMMON)

    def bind(function, lines):
        symbol = lines[0].split('"')[1].removesuffix("All")
        mapping["xrtSsh" + function] = dict(owner="KexInit", symbol=symbol, direct=symbol == "xrtSsh" + function,
                                          overloads=lines)
        methods.extend("    " + line for line in lines)

    bind("CipherIsAead", [f'static extern "xrtSshCipherIsAead" {ATTRS} @c_text_view(0) func isAead(string cipher) as bool'])
    views = "".join(f' @c_output_view({i},"text")' for i in range(3, 8))
    bind("KexInitConfigInit", [
        f'static extern "xl6SshKexDefaults" {ATTRS} @c_outputs(2,3,4,5,6,7){views} '
        'func defaults(c_uint role, bool initial=true) as (c_int, string, string, string, string, string)'])
    for secure in (False, True):
        methods_group = []
        for custom in (False, True):
            code, line = writers(names, secure, custom)
            h.append(code)
            methods_group.append(line)
        bind("KexInitWrite" + ("Secure" if secure else ""), methods_group)
    code, lines = reader(names)
    h.append(code)
    bind("KexInitRead", lines)
    for operation in ("Negotiate", "Features", "GuessSkip"):
        code, lines = pairs(operation, choices)
        h.append(code)
        bind("Kex" + operation, lines)
    xl.extend(["", "export class KexInit", *methods, "end"])
    h.append("#endif")
    if set(mapping) != set(kexinit(table["functions"])):
        raise ValueError("unexpected XSSH KEXINIT function set")
    return mapping, constants, "\n".join(xl) + "\n", "\n\n".join(h) + "\n"


def kex_mapping(package, table):
    mapping, constants, language, header = render(table)
    if ((package / "src/kexinit.xl").read_text(encoding="utf8") != language
            or (package / "include" / HEADER).read_text(encoding="utf8") != header):
        raise ValueError("review XSSH KEXINIT projections")
    return mapping, constants
