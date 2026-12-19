"""Check the offline transport message adapters, including paired EXT_INFO inputs."""

import re

from check_xssh_messages import TYPES, readers, writer


SPECS = {
    "Disconnect": ("xsshdisconnect", "DisconnectView"), "Debug": ("xsshdebug", "DebugView"),
    "Ignore": ("xsshignore", "IgnoreView"), "Unimplemented": ("uint32", "c_uint"),
    "ServiceRequest": ("xsshservice", "ServiceView"), "ServiceAccept": ("xsshservice", "ServiceView"),
    "NewKeys": (None, None), "NewCompress": (None, None),
}



def transport_messages(items):
    return {name: rows for name, rows in items.items()
            if "if defined(XSSH_FEATURE_TRANSPORT_MESSAGE)" in rows[0]["guards"]}


def transport_mapping(package, table):
    language = (package / "src/transport.xl").read_text(encoding="utf8")
    header = (package / "include/xlang_xssh_transport.h").read_text(encoding="utf8")
    records = transport_messages(table["records"])
    constants = {name: int(row["declaration"].split()[-1].removesuffix("u"))
                 for key in ("macros", "enumerators") for name, (row,) in transport_messages(table[key]).items()}
    expected = [f'export const {"c_uchar" if k.startswith("XSSH_MSG_") else "c_uint"} {k} = {v}'
                for k, v in constants.items()]
    bodies = {name: " ".join(body.split()) for name, body in re.findall(
        r"^static inline \w+ xl6Ssh(\w+)\(.*?\n\{\n(.*?)^\}", header, re.M | re.S)}
    mapping = {}
    methods = []

    def check(name, code):
        if bodies.pop(name, None) != code:
            raise ValueError("unexpected XSSH transport adapter " + name)

    def register(name, lines, owner="TransportMessage"):
        overloads = [line.replace("xlang_xssh_messages.h", "xlang_xssh_transport.h") for line in lines]
        mapping["xrtSsh" + name] = dict(owner=owner, symbol="xl6Ssh" + name, direct=False, overloads=overloads)
        methods.extend("    " + line for line in overloads)

    used = {"xsshdisconnectreason", "xsshextension", "xsshextinfo"}
    for name, (record, view) in SPECS.items():
        if record in (None, "uint32"):
            native = record
            fields = [(record, "Sequence")] if record else []
        else:
            native = "XL6Ssh" + view
            fields = [f.split() for f in records[record][0]["fieldDeclarations"]]
            if record not in used:
                expected.append(f'export extern "{native}" struct {view} @header("xlang_xssh_transport.h")')
                expected.extend(f"    {TYPES[t] if t in ('bool', 'uint32') else 'WireRange'} {k}" for t, k in fields)
                expected.append("end")
                used.add(record)
        register(name + "Write", [writer(name, name, fields, check)])
        register(name + "Read", readers(name, name, record, view, native, fields, check))

    def ranges(symbol, name, result):
        for kind in ("bytes", "Buffer"):
            for suffix, ref, tail, i in (("All", "", "", 2), ("", " @c_ref(1)", ", WireRange range", 3)):
                yield (f'static extern "xl6Ssh{symbol}{suffix}" @header("xlang_xssh_transport.h") @no_raise '
                       f'@c_span(0,"const void*","size_t"){ref} @c_outputs(-1,{i}) '
                       f'func {name}({kind} input{tail}) as (c_int, {result})')

    check("MessageType", "*result = 0; xbytesview payload; "
          "if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT; "
          "return xrtSshMessageType(payload, result);")
    check("MessageTypeAll", "return xl6SshMessageType(input, length, NULL, result);")
    register("MessageType", ranges("MessageType", "messageType", "c_uchar"))
    expected.extend(["export class TransportMessage", *methods, "end"])
    methods.clear()
    if (records["xsshextension"][0]["fieldDeclarations"] != ["xstrview Name", "xbytesview Value"]
            or records["xsshextinfo"][0]["fieldDeclarations"] != ["uint32 Count", "uint32 Index", "xsshreader Reader"]):
        raise ValueError("review XSSH extension record layout")
    expected.extend(['export extern "XL6SshExtensionView" struct ExtensionView @header("xlang_xssh_transport.h")',
                     "    WireRange Name", "    WireRange Value", "end",
                     'export extern "XL6SshExtensionCursor" struct ExtensionCursor @header("xlang_xssh_transport.h")',
                     "    WireRange Range", "    c_size Position", "    c_uint Count", "    c_uint Index", "end"])
    check("ExtInfoWrite", "xsshwriter writer = {output, capacity, size}; "
          "int code = xrtSshExtInfoWrite(&writer, entries, count); *next = writer.Size; return code;")
    check("ExtInfoRead", "*result = (XL6SshExtensionCursor){0}; xbytesview payload; "
          "if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT; "
          "xsshextinfo info; int code = xrtSshExtInfoRead(payload, &info); if (code == XSSH_OK) { "
          "result->Range = range ? *range : (XL6SshRange){0, length}; result->Position = info.Reader.Position; "
          "result->Count = info.Count; result->Index = info.Index; } return code;")
    check("ExtInfoReadAll", "return xl6SshExtInfoRead(input, length, NULL, result);")
    check("ExtInfoNext", "*found = false; *result = (XL6SshExtensionView){0}; *next = *cursor; xbytesview payload; "
          "if (!xl6SshMessagePayload(input, length, &cursor->Range, &payload) || cursor->Position < 5 || "
          "cursor->Position > payload.Size || cursor->Index >= cursor->Count || "
          "cursor->Count - cursor->Index > (payload.Size - cursor->Position) / 8) return; "
          "xsshextinfo info = { .Count = cursor->Count, .Index = cursor->Index, .Reader = {payload, cursor->Position} }; "
          "xsshextension value; if (!xrtSshExtInfoNext(&info, &value) || !xrtSshNameValid(value.Name)) return; "
          "result->Name = xl6SshMessageRange(input, value.Name.Data, value.Name.Size); "
          "result->Value = xl6SshMessageRange(input, value.Value.Data, value.Value.Size); "
          "next->Position = info.Reader.Position; next->Index = info.Index; *found = true;")
    register("ExtInfoWrite", [
        'static extern "xl6SshExtInfoWrite" @header("xlang_xssh_transport.h") @no_raise @c_span(0,"void*","size_t") '
        '@c_array_group(2,1,2,"size_t",3) @c_array_record(2,"xsshextension") '
        '@c_array_span_field(2,"Name.Data","Name.Size",0,"const char*","size_t") '
        '@c_array_span_field(2,"Value.Data","Value.Size",1,"const uint8_t*","size_t") '
        '@c_outputs(-1,5) func write(Buffer output, array<bytes> names, array<bytes> values, '
        'int count=-1, c_size size=0) as (c_int, c_size)'], "ExtensionInfo")
    register("ExtInfoRead", ranges("ExtInfoRead", "read", "ExtensionCursor"), "ExtensionInfo")
    register("ExtInfoNext", [
        'static extern "xl6SshExtInfoNext" @header("xlang_xssh_transport.h") @no_raise '
        '@c_span(0,"const void*","size_t") @c_ref(1) @c_outputs(3,4,5) '
        f'func next({src} input, ExtensionCursor cursor) as (bool, ExtensionView, ExtensionCursor)'
        for src in ("bytes", "Buffer")], "ExtensionInfo")
    expected.extend(["export class ExtensionInfo", *methods, "end"])
    actual = [line for line in language.splitlines() if line]
    if (sorted(actual[:len(constants)]) != sorted(expected[:len(constants)])
            or actual[len(constants):] != expected[len(constants):] or bodies or set(records) != used
            or set(mapping) != set(transport_messages(table["functions"]))):
        raise ValueError("review XSSH transport projections")
    return mapping, constants
