"""Audit the owned XSSH transport core and the value projections published by it."""

import re


def transport_core(items):
    return {name: rows for name, rows in items.items() if "if defined(XSSH_FEATURE_TRANSPORT_CORE)" in rows[0]["guards"]}


def transport_core_mapping(package, table):
    language = (package / "src/transport_core.xl").read_text(encoding="utf8")
    native = (package / "native/transport_core.c").read_text(encoding="utf8")
    header = (package / "include/xlang_xssh_transport_core.h").read_text(encoding="utf8")
    constants = {name: int(row["declaration"].split()[-1])
                 for name, (row,) in transport_core(table["enumerators"]).items()}
    records = transport_core(table["records"])
    if set(records) != {"xsshtransportpending", "xsshtransportcore", "xsshtransportpacketkind"}:
        raise ValueError("review XSSH transport core records")
    types = {"uint64": "uint64", "uint8": "c_uchar", "bool": "bool", "xsshtransportpacketkind": "c_uint"}
    fields = [s.split() for s in records["xsshtransportpending"][0]["fieldDeclarations"]]
    record = ('export extern "xsshtransportpending" struct TransportPending @header("xlang_xssh_transport_core.h")\n'
              + "".join(f"    {types[kind]} {key}\n" for kind, key in fields) + "end")
    expected = [f"export const c_uint {key} = {value}" for key, value in constants.items()]
    if (record not in language or sorted(expected) != sorted(l for l in language.splitlines() if l.startswith("export const"))
            or '@lifetime("owned") @policy("xl6SshTransportCorePolicy") @scope("XL6SshTransportScope")' not in language):
        raise ValueError("transport core records or lifetime")
    adapters = {name: " ".join(body.split()) for name, body in re.findall(
        r"^(?:static inline )?\w+ xl6SshTransportCore(\w+)\([^;{]+\)\n\{\n(.*?)^\}", native + "\n" + header, re.M | re.S)}
    used = set()
    methods = [l.strip() for l in language.splitlines() if l.startswith(("    extern ", "    static extern "))]
    mapping = {}

    def check(op, signature, *parts, target=None, factory=False):
        name = target or op
        symbol = "xl6SshTransportCore" + name
        line = ("static " if factory else "") + f'extern "{symbol}" @no_raise ' + signature
        body = adapters.get(name, "")
        used.add(name)
        if line not in methods or not body or any(part not in body for part in parts):
            raise ValueError("transport core projection " + name)
        methods.remove(line)
        if op:
            key = "xrtSshTransportCore" + op
            mapping.setdefault(key, dict(owner="TransportCore", symbol=symbol, direct=False, overloads=[]))["overloads"].append(line)

    check("Init", '@c_result("owned_view") @factory(3,0,_dropTransportCore) '
          'func init(c_uint role, c_double timerSeconds, c_uint maxPacketSize=0) as TransportCore',
          "xl6SshTransportCoreCreate(role, timer, NULL, limit, output)", target="Default", factory=True)
    check("Init", '@c_ref(2) @c_result("owned_view") @factory(4,0,_dropTransportCore) '
          'func init(c_uint role, c_double timerSeconds, RekeyPolicy policy, c_uint maxPacketSize=0) as TransportCore',
          "xrtSshTransportCoreInit(&core->value, (xsshrole)role, limit, policy, timer)",
          "xrtFree(core); xrtSetErrorKind(XERR_ARGUMENT);", target="Create", factory=True)
    for op in ("ReadCommit", "WriteCommit", "RekeyCheck"):
        method = op[0].lower() + op[1:]
        check(op, f"@c_outputs(-1,2) func {method}(c_double timerSeconds) as (c_int, c_uint)",
              "xsshrekeydecision value = XSSH_REKEY_NONE;",
              f"xrtSshTransportCore{op}(&core->value, timer, &value); *decision = (uint32)value; return code;")
    for op in ("Read", "Write"):
        check("Set" + op + "AesGcm",
              f"@c_bytes_view(0) @c_bytes_view(1) func set{op}AesGcm(bytes key, bytes initialIv, c_double timerSeconds) as c_int",
              f"return xrtSshTransportCoreSet{op}AesGcm(&core->value, key, iv, timer);")
    for op, result in (("Clear", ""), ("Close", ""), ("IdentificationCommit", " as c_int"),
                       ("ReadAbort", " as c_int"), ("WriteAbort", " as c_int"),
                       ("CanApplication", " as bool"), ("KexReplyNeeded", " as bool"), ("KexComplete", " as bool"),
                       ("ReadKeysPending", " as bool"), ("WriteKeysPending", " as bool"), ("RekeyRequest", " as bool")):
        method = "shutdown" if op == "Close" else op[0].lower() + op[1:]
        params = "c_uint direction" if op in ("IdentificationCommit", "CanApplication") else ""
        args = ", (xsshtransportdirection)direction" if params else ""
        prefix = "return " if result else ""
        check(op, f"func {method}({params}){result}", f"{prefix}xrtSshTransportCore{op}(&core->value{args});")

    write = '@c_span(0,"void*","size_t") @c_bytes_view(1) '
    args = "Buffer output, bytes payload, c_double timerSeconds"
    call = "xrtSshTransportCoreWritePrepareWithPadding(&core->value, &writer, payload, "
    check("WritePrepareWithPadding", write + f"@c_outputs(-1,6) func writePrepare({args}, c_size size=0) as (c_int, c_size)",
          call + "xrtSshSecurePadding, NULL, timer); *next = writer.Size;", target="WritePrepare")
    buf = '@c_span(0,"void*","size_t") @c_span(1,"const void*","size_t") '
    check("WritePrepareWithPadding", buf + "@c_outputs(-1,7) func writePrepare(Buffer output, Buffer payload, "
          "c_double timerSeconds, c_size size=0) as (c_int, c_size)",
          "xl6SshTransportCoreWriteBuffer(core, data, capacity, input, length, NULL, timer, size, next);", target="WriteBufferAll")
    check("WritePrepareWithPadding", buf + "@c_ref(2) @c_outputs(-1,8) func writePrepare(Buffer output, Buffer payload, "
          "WireRange range, c_double timerSeconds, c_size size=0) as (c_int, c_size)",
          "*next = size; if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT;",
          "xl6SshTransportCoreWritePrepare(core, data, capacity, payload, timer, size, next);", target="WriteBuffer")
    check("WritePrepareWithPadding", write + '@c_sync_callback(3,-1,0,"last","xlang_xssh_packet.h") '
          f'@c_outputs(-1,8) func writePrepareWithPadding({args}, func(Padding) as bool padding, c_size size=0) as (c_int, c_size)',
          "XL6SshPaddingSource source = {callback, user};", call + "xl6SshPaddingInvoke, &source, timer); *next = writer.Size;")

    span = '@c_span(0,"const void*","size_t") '
    for kind in ("bytes", "Buffer"):
        check("Inspect", span + f"@c_outputs(-1,4) func inspect({kind} input, c_size position=0) as (c_int, PacketNeed)",
              "if (position > length) return XSSH_ERROR_ARGUMENT;", "xrtSshTransportCoreInspect(&core->value, &reader, need)")
        check("ReadPrepare", span + '@c_span(1,"void*","size_t") @c_outputs(-1,7,8,9) '
              f'func readPrepare({kind} input, Buffer plain, c_double timerSeconds, c_size position=0) as (c_int, PacketView, c_size, bool)',
              "core->value.Codec.ReadMode != XSSH_PACKET_MODE_PLAIN",
              "xrtSshTransportCoreReadPrepare(&core->value, &reader, &packet, plain, capacity, timer);",
              "xl6SshReadStatus(code, clean); *next = reader.Position; *inPlain = code == XSSH_OK && useWorkspace;",
              "xl6SshOffsets(&packet, useWorkspace ? plain : data)")
        check("KexConfigure", span + '@c_span(1,"const void*","size_t") @c_ref(2) @c_ref(3) '
              f'func kexConfigure({kind} client, {kind} server, KexSelection selection, KexRules rules) as c_int',
              "client, clientSize, NULL, server, serverSize, NULL, selection, rules", target="KexConfigureAll")
        check("KexConfigure", span + '@c_ref(1) @c_span(2,"const void*","size_t") @c_ref(3) @c_ref(4) @c_ref(5) '
              f'func kexConfigure({kind} client, WireRange clientRange, {kind} server, WireRange serverRange, '
              'KexSelection selection, KexRules rules) as c_int',
              "xl6SshTransportProposals(client, clientSize, clientRange, server, serverSize, serverRange, selection, &left, &right, &chosen)",
              "core->value.State.Role == XSSH_ROLE_CLIENT",
              "xrtSshTransportCoreKexConfigure(&core->value, localClient ? &left : &right, localClient ? &right : &left, &chosen, rules)")

    for op, field, kind in (("Snapshot", "State", "TransportState"), ("Budget", "Rekey", "RekeyState"),
                            ("ReadInfo", "Read", "TransportPending"), ("WriteInfo", "Write", "TransportPending")):
        check(None, f"@c_output(1) func {op[0].lower() + op[1:]}() as {kind}", f"*result = core->value.{field};", target=op)
    for op in ("ReadSequence", "WriteSequence"):
        check(None, f"get {op[0].lower() + op[1:]}() as c_uint", f"return core->value.Codec.{op};", target=op)
    if (set(mapping) != set(transport_core(table["functions"])) or set(adapters) != used | {"Drop"}
            or methods != ['extern "xl6ForeignViewCloseV1" @no_raise @c_control(0) @c_result("bool_status") func close()']):
        raise ValueError("review XSSH transport core surface")
    guards = ["xrtSshTransportCoreClear(&core->value); xrtFree(core);", "if (core->active) { xrtSetErrorKind(XERR_STATE);",
              "core->active = true;", "(*(XL6SshTransportCore**)scope)->active = false;",
              ".CallBegin = beginTransportCore, .CallEnd = endTransportCore, .Busy = busyTransportCore,",
              ".Destroy = destroyTransportCore, .DestroyUnadopted = destroyTransportCore,",
              "XL6_FOREIGN_VIEW_DEFER_ACTIVE_DESTROY | XL6_FOREIGN_VIEW_DESTROY_OWNS_NATIVE_SCOPE"]
    if not all(part in " ".join(native.split()) for part in guards):
        raise ValueError("transport core lifecycle guards")
    return mapping, constants
