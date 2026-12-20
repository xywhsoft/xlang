"""Project the offline SSH forwarding message codecs and their envelope fields."""

import json


HEADER = "xlang_xssh_forward.h"
RECORDS = {
    "xsshtcpipforward": ["xbytesview Address", "uint32 Port"],
    "xsshtcpipopen": ["xbytesview Host", "uint32 Port", "xbytesview Originator", "uint32 OriginatorPort"],
}


def forward_wire(items):
    return {name: rows for name, rows in items.items() if "if defined(XSSH_FEATURE_FORWARD_MESSAGE)" in rows[0]["guards"]}


def render(table):
    if {k: row["fieldDeclarations"] for k, (row,) in forward_wire(table["records"]).items()} != RECORDS:
        raise ValueError("review forwarding records")
    constants = {name: json.loads(row["declaration"].split()[-1]) for name, (row,) in forward_wire(table["macros"]).items()}
    source = [f"export const string {name} = {json.dumps(value)}" for name, value in constants.items()]
    source.append("")
    header = ["#ifndef XLANG_XSSH_FORWARD_H", "#define XLANG_XSSH_FORWARD_H", "", '#include "xlang_xssh_messages.h"', ""]
    mapping = {}
    begin = ["uint32 Sender", "uint32 Window", "uint32 MaxPacket"]
    for name in ("TcpipForward", "TcpipOpen"):
        ctype = "XL6Ssh" + name
        source.append(f'export extern "{ctype}" struct {name} @header("{HEADER}")')
        header.append(f"typedef struct {ctype} {{")
        for field in (begin if name == "TcpipOpen" else []) + RECORDS["xssh" + name.lower()]:
            kind, key = field.split()
            source.append(f"    {'WireRange' if kind == 'xbytesview' else 'c_uint'} {key}")
            header.append(f"    {'XL6SshRange' if kind == 'xbytesview' else 'uint32'} {key};")
        source.extend(["end", ""])
        header.extend(["} " + ctype + ";", ""])

    source.append("export class ForwardMessage")

    def expose(op, attrs, signature, suffix=""):
        symbol = "xl6Ssh" + op + suffix
        line = f'static extern "{symbol}" @header("{HEADER}") @no_raise {attrs} func {signature}'
        source.append("    " + line)
        mapping.setdefault("xrtSsh" + op, dict(owner="ForwardMessage", symbol=symbol,
                           direct=False, overloads=[]))["overloads"].append(line)

    for base, name in [("TcpipForward", "Request"), ("TcpipForwardCancel", "Cancel"),
                       ("TcpipForwardSuccess", "Success"), ("DirectTcpipOpen", "DirectOpen"),
                       ("ForwardedTcpipOpen", "ForwardedOpen")]:
        channel = base.endswith("Open")
        success = name == "Success"
        result = "c_uint" if success else "TcpipOpen" if channel else "TcpipForward"
        ctype = "uint32" if success else "XL6Ssh" + result
        native = "xssh" + result.lower()
        op = base + "Write"
        attrs = ['@c_span(0,"void*","size_t")']
        params, types, names = [], [], []
        fields = ["uint32 Port"] if success else (begin if channel else []) + RECORDS[native]
        for index, field in enumerate(fields, 1):
            kind, key = field.split()
            variable = key[0].lower() + key[1:]
            if kind == "xbytesview":
                attrs.append(f"@c_bytes_view({index})")
            names.append(variable)
            types.append(kind + " " + variable)
            params.append(("bytes " if kind == "xbytesview" else "c_uint ") + variable)
        attrs.append(f"@c_outputs(-1,{len(fields) + 3})")
        expose(op, " ".join(attrs), f"write{name}(Buffer output, {', '.join(params)}, c_size size=0) as (c_int, c_size)")
        header.extend([f"static inline int xl6Ssh{op}(void* output, size_t capacity,",
                       f"    {', '.join(types)}, size_t size, size_t* next)", "{",
                       "    xsshwriter writer = {output, capacity, size};",
                       f"    int status = xrtSsh{op}(&writer, {', '.join(names)});",
                       "    *next = writer.Size;", "    return status;", "}", ""])
        op = base + "Read"
        for kind in ("bytes", "Buffer"):
            for sliced in (False, True):
                args = f"{kind} input" + (", WireRange range" if sliced else "")
                attr = '@c_span(0,"const void*","size_t") ' + ("@c_ref(1) " if sliced else "")
                expose(op, attr + f"@c_outputs(-1,{3 if sliced else 2})",
                       f"read{name}({args}) as (c_int, {result})", "" if sliced else "All")
        header.extend([f"static inline int xl6Ssh{op}(const void* input, size_t length,",
                       f"    const XL6SshRange* range, {ctype}* result)", "{",
                       "    xbytesview payload;", f"    *result = ({ctype}){{0}};",
                       "    if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT;"])
        if success:
            header.append(f"    return xrtSsh{op}(payload, result);")
        else:
            message = "ChannelOpen" if channel else "GlobalRequest"
            header.extend([f"    xssh{message.lower()} envelope;", f"    {native} value;",
                           f"    int status = xrtSsh{message}Read(payload, &envelope);",
                           "    if (status != XSSH_OK) return status;",
                           f"    status = xrtSsh{op}(&envelope, &value);",
                           "    if (status != XSSH_OK) return status;"])
            if channel:
                for field in begin:
                    key = field.split()[1]
                    header.append(f"    result->{key} = envelope.{key};")
            for field in RECORDS[native]:
                kind, key = field.split()
                value = f"value.{key}"
                if kind == "xbytesview":
                    value = f"xl6SshMessageRange(input, value.{key}.Data, value.{key}.Size)"
                header.append(f"    result->{key} = {value};")
            header.append("    return XSSH_OK;")
        header.extend(["}", "", f"static inline int xl6Ssh{op}All(const void* input, size_t length, {ctype}* result)",
                       "{", f"    return xl6Ssh{op}(input, length, NULL, result);", "}", ""])
    if set(mapping) != set(forward_wire(table["functions"])):
        raise ValueError("review SSH forwarding message API")
    source.extend(["end", ""])
    header.extend(["#endif", ""])
    return "\n".join(source), "\n".join(header), mapping, constants


def forward_mapping(package, table):
    language, header, mapping, constants = render(table)
    if (language != (package / "src/forward.xl").read_text(encoding="utf8") or
            header != (package / "include" / HEADER).read_text(encoding="utf8")):
        raise ValueError("forwarding message parameters, envelope or output ranges changed")
    return mapping, constants
