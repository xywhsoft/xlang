"""Verify the channel and global message projections against the pinned native records."""

import re


def messages(items):
    guards = {"if defined(XSSH_FEATURE_CHANNEL_MESSAGE)", "if defined(XSSH_FEATURE_CONNECTION_MESSAGE)"}
    return {name: rows for name, rows in items.items() if guards.intersection(rows[0]["guards"])}


# The message-specific record also defines the order of the writer's fields.
CHANNEL = {
    "Open": "xsshchannelopen", "OpenConfirmation": "xsshchannelconfirmation",
    "OpenFailure": "xsshchannelopenfailure", "WindowAdjust": "xsshchanneladjust",
    "Data": "xsshchanneldata", "ExtendedData": "xsshchannelextendeddata",
    "Eof": "uint32", "Close": "uint32", "Request": "xsshchannelrequest",
    "Success": "uint32", "Failure": "uint32",
}
GLOBAL = {"Request": "xsshglobalrequest", "Success": "xbytesview", "Failure": None}
TYPES = {"uint32": "c_uint", "bool": "bool", "xbytesview": "bytes", "xstrview": "string"}
NAMES = {"Type": "kind", "Bytes": "amount", "Data": "payload"}


def message_mapping(package, table):
    language = (package / "src/messages.xl").read_text(encoding="utf8")
    header = (package / "include/xlang_xssh_messages.h").read_text(encoding="utf8")
    constants = {name: int(row["declaration"].split()[2].removesuffix("u"))
                 for name, (row,) in messages(table["macros"]).items()}
    records = messages(table["records"])
    used = set()
    expected = [f"export const c_uint {key} = {value}" for key, value in constants.items()]
    mapping = {}
    classes = []
    bodies = {name: " ".join(body.split()) for name, body in re.findall(
        r"^static inline \w+ xl6Ssh(\w+)\(.*?\n\{\n(.*?)^\}", header, re.M | re.S)}

    def check(name, code):
        if bodies.pop(name, None) != code:
            raise ValueError("unexpected XSSH message adapter " + name)

    check("MessagePayload", "if (!range) { *payload = (xbytesview){data, length}; return true; } "
          "if (range->Offset > length || range->Size > length - range->Offset) return false; "
          "payload->Data = data ? (cbytes)data + range->Offset : NULL; payload->Size = range->Size; return true;")
    check("MessageRange", "return (XL6SshRange){(size_t)((cbytes)start - (cbytes)base), length};")
    for family, group in (("Channel", CHANNEL), ("Global", GLOBAL)):
        functions = []
        for op, record in group.items():
            name = family + op
            if record in records:
                used.add(record)
                fields = [field.split() for field in records[record][0]["fieldDeclarations"]]
                result, native = name + "View", "XL6Ssh" + name + "View"
                expected.append(f'export extern "{native}" struct {result} @header("xlang_xssh_messages.h")')
                expected.extend(f"    {TYPES[t] if t in ('bool', 'uint32') else 'WireRange'} {k}" for t, k in fields)
                expected.append("end")
            elif record == "uint32":
                fields, result, native = [(record, "Recipient")], "c_uint", "uint32"
            elif record == "xbytesview":
                fields, result, native = [(record, "Fields")], "WireRange", "XL6SshRange"
            elif record is None:
                fields, result, native = [], None, None
            else:
                raise ValueError("missing XSSH message record " + record)
            write = writer(name, op, fields, check)
            reads = readers(name, op, record, result, native, fields, check)
            for suffix, lines in (("Write", [write]), ("Read", reads)):
                mapping["xrtSsh" + name + suffix] = dict(owner=family + "Message", symbol="xl6Ssh" + name + suffix,
                                                        direct=False, overloads=lines)
                functions.extend("    " + line for line in lines)
        classes += ["export class " + family + "Message", *functions, "end"]
    actual = [line for line in language.splitlines() if line]
    if (sorted(actual[:len(constants)]) != sorted(expected[:len(constants)])
            or actual[len(constants):] != expected[len(constants):] + classes
            or set(mapping) != set(messages(table["functions"]))
            or bodies or set(records) != used):
        raise ValueError("review XSSH message projections")
    return mapping, constants


def writer(name, op, fields, check):
    params = [(t, NAMES.get(field, field[0].lower() + field[1:])) for t, field in fields]
    args = "".join(", " + key for _, key in params)
    check(name + "Write", "xsshwriter writer = {output, capacity, size}; "
          f"int code = xrtSsh{name}Write(&writer{args}); *next = writer.Size; return code;")
    attrs = '@c_span(0,"void*","size_t")'
    for i, (t, key) in enumerate(params, 1):
        if t in ("xstrview", "xbytesview"):
            attrs += f' @c_{"text" if t == "xstrview" else "bytes"}_view({i})'
    args = "".join(f", {TYPES[t]} {key}" for t, key in params)
    return (f'static extern "xl6Ssh{name}Write" @header("xlang_xssh_messages.h") @no_raise {attrs} '
            f'@c_outputs(-1,{len(fields) + 3}) func write{op}(Buffer output{args}, c_size size=0) as (c_int, c_size)')


def readers(name, op, record, result, native, fields, check):
    out = ", result" if result else ""
    check(name + "ReadAll", f"return xl6Ssh{name}Read(input, length, NULL{out});")
    code = "xbytesview payload; "
    if result:
        code += f"*result = ({native}){{0}}; "
    code += "if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT; "
    if record in (None, "uint32"):
        code += f"return xrtSsh{name}Read(payload{out});"
    else:
        code += f"{record} value; int code = xrtSsh{name}Read(payload, &value); if (code == XSSH_OK) {{ "
        for t, field in fields:
            lhs, rhs = ("*result", "value") if record == "xbytesview" else ("result->" + field, "value." + field)
            if t in ("xstrview", "xbytesview"):
                rhs = f"xl6SshMessageRange(input, {rhs}.Data, {rhs}.Size)"
            code += f"{lhs} = {rhs}; "
        code += "} return code;"
    check(name + "Read", code)
    lines = []
    for src in ("bytes", "Buffer"):
        for suffix, ref, extra, pos in (("ReadAll", "", "", 2), ("Read", " @c_ref(1)", ", WireRange range", 3)):
            output = f" @c_outputs(-1,{pos})" if result else ""
            returns = f"(c_int, {result})" if result else "c_int"
            lines.append(f'static extern "xl6Ssh{name}{suffix}" @header("xlang_xssh_messages.h") @no_raise '
                         f'@c_span(0,"const void*","size_t"){ref}{output} func read{op}({src} input{extra}) as {returns}')
    return lines
