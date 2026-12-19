"""Check the PTY request and pointer-free terminal mode cursor against the XSSH inventory."""

import json
import re


def pty(items):
    return {name: rows for name, rows in items.items() if "if defined(XSSH_FEATURE_CHANNEL_PTY)" in rows[0]["guards"]}


def pty_mapping(package, table):
    source = (package / "src/pty.xl").read_text(encoding="utf8")
    header = (package / "include/xlang_xssh_pty.h").read_text(encoding="utf8")
    bodies = {name: " ".join(body.split()) for name, body in re.findall(
        r"^static inline \w+ xl6Ssh(\w+)\([^;{]+\)\n\{\n(.*?)^\}", header, re.M | re.S)}
    constants = {}
    expected = []
    for name, (row,) in sorted(pty(table["macros"]).items()):
        value = row["declaration"].split(maxsplit=2)[2]
        kind = "string" if value.startswith('"') else "c_uchar"
        constants[name] = json.loads(value.removesuffix("u"))
        expected.append(f"export const {kind} {name} = " + json.dumps(constants[name]))

    records = pty(table["records"])
    if records["xsshterminalmodes"][0]["fieldDeclarations"] != [
        "xsshreader Reader", "size_t Count", "size_t Index", "bool Unsupported"
    ]:
        raise ValueError("unexpected terminal mode reader")
    types = {"uint8": "c_uchar", "uint32": "c_uint", "size_t": "c_size", "bool": "bool", "xbytesview": "WireRange"}
    for record, target, name in (("xsshterminalmode", "xsshterminalmode", "TerminalMode"),
                                 ("xsshterminalmodes", "XL6SshTerminalCursor", "TerminalCursor"),
                                 ("xsshchannelpty", "XL6SshPtyView", "PtyView")):
        fields = records[record][0]["fieldDeclarations"]
        if name == "TerminalCursor":
            fields = ["xbytesview Range", *fields[1:]]
        if name == "PtyView":
            fields = ["uint32 Recipient", "bool WantReply", *fields]
        expected.append(f'export extern "{target}" struct {name} @header("xlang_xssh_pty.h")')
        expected.extend(f"    {types[t]} {key}" for t, key in (field.split() for field in fields))
        expected.append("end")

    mapping = {}

    def bind(op, attrs, signature, suffix=""):
        symbol = "xl6Ssh" + op
        name = "xrtSsh" + op
        line = f'static extern "{symbol}{suffix}" @header("xlang_xssh_pty.h") @no_raise {attrs} func {signature}'
        expected.append("    " + line)
        mapping.setdefault(name, dict(owner=owner, symbol=symbol, direct=False, overloads=[]))["overloads"].append(line)
        target = symbol + "(input, length, NULL, result)" if suffix else name + "("
        if target not in bodies.get(op + suffix, ""):
            raise ValueError("unexpected terminal operation " + op + suffix)

    write = '@c_span(0,"void*","size_t") '
    read = '@c_span(0,"const void*","size_t") '
    for owner, op, result in (("TerminalModes", "TerminalModesRead", "TerminalCursor"),
                              ("ChannelPty", "ChannelPtyRead", "PtyView")):
        expected.append("export class " + owner)
        if owner == "TerminalModes":
            bind("TerminalModeWrite", write + "@c_outputs(-1,5)",
                 "write(Buffer output, c_uchar opcode, c_uint value, c_size position=0) as (c_int, c_size)")
            bind("TerminalModeEnd", write + "@c_outputs(-1,3)", "finish(Buffer output, c_size position=0) as (c_int, c_size)")
        else:
            bind("ChannelPtyWrite", write + "@c_bytes_view(3) @c_bytes_view(8) @c_outputs(-1,11)",
                 "write(Buffer output, c_uint recipient, bool wantReply, bytes terminal, c_uint columns, c_uint rows, "
                 "c_uint pixelWidth, c_uint pixelHeight, bytes modes, c_size position=0) as (c_int, c_size)")
        for kind in ("bytes", "Buffer"):
            bind(op, read + "@c_outputs(-1,2)", f"read({kind} input) as (c_int, {result})", "All")
            bind(op, read + "@c_ref(1) @c_outputs(-1,3)", f"read({kind} input, WireRange range) as (c_int, {result})")
        if owner == "TerminalModes":
            for kind in ("bytes", "Buffer"):
                bind("TerminalModesNext", read + "@c_ref(1) @c_outputs(3,4,5)",
                     f"next({kind} input, TerminalCursor cursor) as (bool, TerminalMode, TerminalCursor)")
        expected.append("end")
    if set(mapping) != set(pty(table["functions"])) or [s for s in source.splitlines() if s] != expected:
        raise ValueError("unexpected PTY declarations")
    for op in ("TerminalModesRead", "ChannelPtyRead"):
        if "if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT;" not in bodies[op]:
            raise ValueError("unchecked PTY payload")
    for field in ("Terminal", "Modes"):
        if (f"result->{field} = xl6SshMessageRange(input, pty.{field}.Data, pty.{field}.Size);"
                not in bodies["ChannelPtyRead"]):
            raise ValueError("incorrect PTY offset")
    if ("xrtSshChannelRequestRead(payload, &envelope)" not in bodies["ChannelPtyRead"]
            or "terminal, columns, rows, pixelWidth, pixelHeight, modes)" not in bodies["ChannelPtyWrite"]
            or "result->Range = range ? *range : (XL6SshRange){0, length};" not in bodies["TerminalModesRead"]
            or not all(test in bodies["TerminalModesNext"] for test in (
                "if (!xl6SshMessagePayload(input, length, &cursor->Range, &payload) || "
                "cursor->Index >= cursor->Count || cursor->Count > payload.Size / 5) return;",
                ".Reader = {payload, cursor->Index * 5}", "*next = *cursor;", "next->Index = modes.Index;"))):
        raise ValueError("incorrect PTY projection or cursor")
    return mapping, constants
