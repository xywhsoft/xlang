"""Render and check XSSH channel request adapters from the upstream request declarations."""

import json
import re


HEADER = "xlang_xssh_requests.h"
VALUE_TYPES = {"uint32": "c_uint", "bool": "bool"}
INPUT_TYPES = {"xstrview": "string", "xbytesview": "bytes"}
PARAMETERS = {"uint32": "i", "bool": "b", "xstrview": "", "xbytesview": ""}


def requests(items):
    return {name: rows for name, rows in items.items() if "if defined(XSSH_FEATURE_CHANNEL_REQUEST)" in rows[0]["guards"]}


def arguments(functions, key):
    row, = functions["xrtSshChannel" + key]
    signature = " ".join(row["declaration"].split())
    return [part.strip() for part in signature.partition("(")[2].partition(")")[0].split(",")]


def request_specs(table):
    """Pair one writer with its reader. Check the order and type of every payload field."""
    functions = requests(table["functions"])
    records = requests(table["records"])
    used = set()
    for entry in sorted(functions):
        if not entry.endswith("Write"):
            continue
        op = entry.removeprefix("xrtSshChannel").removesuffix("Write")
        write = arguments(functions, op + "Write")
        read = arguments(functions, op + "Read")
        if write[:2] != ["xsshwriter* pWriter", "uint32 iRecipient"] or read[0] != "const xsshchannelrequest* pRequest":
            raise ValueError("unexpected XSSH channel request arguments " + op)
        reply = write[2:3] == ["bool bWantReply"]
        fields = []
        for param in write[3 if reply else 2:]:
            t, name = param.split()
            if t not in PARAMETERS or not name.startswith(PARAMETERS[t]):
                raise ValueError("unknown XSSH request field " + param)
            fields.append((t, name.removeprefix(PARAMETERS[t])))
        out = read[1].split("*")[0] if len(read) == 2 else None
        if out in records:
            used.add(out)
            record, = records[out]
            if record["fieldDeclarations"] != [f"{t} {name}" for t, name in fields]:
                raise ValueError("request reader and writer disagree " + op)
        elif (out and (len(fields) != 1 or out != fields[0][0])) or (not out and fields):
            raise ValueError("unexpected request output " + op)
        if len(read) != 1 + bool(out) or (out and not read[1].startswith(out + "* ")):
            raise ValueError("unexpected XSSH channel request result " + op)
        yield op, reply, fields, out
    if used != set(records):
        raise ValueError("unexpected XSSH request records")


def write_adapter(op, reply, fields):
    args = [("uint32", "recipient")]
    if reply:
        args.append(("bool", "wantReply"))
    args.extend((kind, name[0].lower() + name[1:]) for kind, name in fields)
    params = ", ".join(f"{kind} {name}" for kind, name in args)
    values = ", ".join(name for _, name in args)
    code = f"""static inline int xl6SshChannel{op}Write(void* output, size_t capacity, {params},
                                           size_t position, size_t* next)
{{
    xsshwriter writer = {{output, capacity, position}};
    int code = xrtSshChannel{op}Write(&writer, {values});
    *next = writer.Size;
    return code;
}}"""
    attr = '@c_span(0,"void*","size_t")'
    for index, (kind, _) in enumerate(args, 1):
        if kind in INPUT_TYPES:
            attr += f' @c_{"bytes" if kind == "xbytesview" else "text"}_view({index})'
    types = VALUE_TYPES | INPUT_TYPES
    params = ", ".join(f"{types[kind]} {name}" for kind, name in args)
    line = (f'    static extern "xl6SshChannel{op}Write" @header("{HEADER}") @no_raise {attr} '
            f'@c_outputs(-1,{len(args) + 3}) func write{op}(Buffer output, {params}, '
            'c_size position=0) as (c_int, c_size)')
    return code, [line]


def read_adapter(op, result, fields, out):
    view = "XL6Ssh" + result
    declare = f"    {out} value;\n" if out else ""
    arg = ", &value" if out else ""
    assign = []
    for kind, name in fields:
        expr = f"value.{name}" if out.startswith("xssh") else "value"
        if kind in INPUT_TYPES:
            expr = f"xl6SshMessageRange(input, {expr}.Data, {expr}.Size)"
        assign.append(f"        result->{name} = {expr};\n")
    code = f"""static inline int xl6SshChannel{op}Read(const void* input, size_t length, const XL6SshRange* range,
                                          {view}* result)
{{
    *result = ({view}){{0}};
    xbytesview payload;
    if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT;
    xsshchannelrequest request;
    int code = xrtSshChannelRequestRead(payload, &request);
    if (code != XSSH_OK) return code;
{declare}    code = xrtSshChannel{op}Read(&request{arg});
    if (code == XSSH_OK) {{
        result->Recipient = request.Recipient;
        result->WantReply = request.WantReply;
{''.join(assign)}    }}
    return code;
}}

static inline int xl6SshChannel{op}ReadAll(const void* input, size_t length, {view}* result)
{{
    return xl6SshChannel{op}Read(input, length, NULL, result);
}}"""
    lines = []
    for kind in ("bytes", "Buffer"):
        for suffix, extra, outputs in (("All", "", "@c_outputs(-1,2)"), ("", ", WireRange range", "@c_ref(1) @c_outputs(-1,3)")):
            lines.append(f'    static extern "xl6SshChannel{op}Read{suffix}" @header("{HEADER}") @no_raise '
                         f'@c_span(0,"const void*","size_t") {outputs} func read{op}({kind} input{extra}) as (c_int, {result})')
    return code, lines


def render_requests(table):
    constants = {key: json.loads(entry["declaration"].split(maxsplit=2)[2])
                 for key, (entry,) in sorted(requests(table["macros"]).items())}
    language = [f"export const string {name} = {json.dumps(value)}" for name, value in constants.items()]
    native = ['#ifndef XLANG_XSSH_REQUESTS_H\n#define XLANG_XSSH_REQUESTS_H\n\n#include "xlang_xssh_messages.h"']
    direct = "xrtSshChannelSignalValid"
    valid = f'    static extern "{direct}" @header("{HEADER}") @no_raise @c_text_view(0) func signalValid(string signal) as bool'
    methods = ["export class ChannelRequest", valid]
    mapping = {direct: dict(owner="ChannelRequest", symbol=direct, direct=True, overloads=[valid.strip()])}
    for op, reply, fields, out in request_specs(table):
        view = "Channel" + op + "View"
        record = [f"typedef struct XL6Ssh{view} {{"]
        language.extend(["", f'export extern "XL6Ssh{view}" struct {view} @header("{HEADER}")'])
        for kind, name in [("uint32", "Recipient"), ("bool", "WantReply"), *fields]:
            record.append(f'    {"XL6SshRange" if kind in INPUT_TYPES else kind} {name};')
            language.append(f'    {VALUE_TYPES.get(kind, "WireRange")} {name}')
        record.append(f"}} XL6Ssh{view};")
        native.append("\n".join(record))
        language.append("end")
        for suffix, (code, lines) in (("Write", write_adapter(op, reply, fields)),
                                      ("Read", read_adapter(op, view, fields, out))):
            key = "Channel" + op + suffix
            mapping["xrtSsh" + key] = dict(owner="ChannelRequest", symbol="xl6Ssh" + key, direct=False,
                                            overloads=[line.strip() for line in lines])
            native.append(code)
            methods.extend(lines)
    if set(mapping) != set(requests(table["functions"])):
        raise ValueError("unexpected channel request surface")
    return ("\n".join([*language, "", *methods, "end", ""]),
            "\n\n".join([*native, "#endif\n"]), mapping, constants)


def request_mapping(package, table):
    language, native, mapping, constants = render_requests(table)
    if ((package / "src/requests.xl").read_text(encoding="utf8") != language or
            (package / "include" / HEADER).read_text(encoding="utf8") != native):
        raise ValueError("XSSH channel requests differ from upstream projections")
    return mapping, constants
