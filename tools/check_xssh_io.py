"""Check XSSH channel I/O signatures, native dispatch and ownership transitions."""

import re


def channel_io(items):
    return {name: rows for name, rows in items.items() if "if defined(XSSH_FEATURE_CHANNEL_IO)" in rows[0]["guards"]}


def io_mapping(package, table):
    source = (package / "src/channel_io.xl").read_text(encoding="utf8")
    native = (package / "native/channel_io.c").read_text(encoding="utf8")
    header = (package / "include/xlang_xssh_channel_io.h").read_text(encoding="utf8")
    records = channel_io(table["records"])
    fields = records["xsshchannelioconfig"][0]["fieldDeclarations"]
    if fields != ["size_t ReceiveLimit", "size_t SendLimit"] or (
        'export extern "xsshchannelioconfig" struct ChannelIoConfig @header("xlang_xssh_channel_io.h")\n'
        '    c_size ReceiveLimit\n    c_size SendLimit\nend' not in source
    ):
        raise ValueError("XSSH channel I/O limits")
    constants = {name: int(row["declaration"].split()[-1].removesuffix("u"))
                 for key in ("enumerators", "macros") for name, (row,) in channel_io(table[key]).items()}
    if sorted(line for line in source.splitlines() if line.startswith("export const")) != sorted(
            f"export const c_uint {key} = {value}" for key, value in constants.items()):
        raise ValueError("XSSH channel I/O constants")

    io = source.partition('export extern "XL6SshIo*" class ChannelIo ')[2]
    methods = [line.strip() for line in io.splitlines() if 'extern "xl6SshIo' in line]
    bodies = {name: " ".join(body.split()) for name, body in re.findall(
        r"^(?:static inline )?\w+ xl6SshIo(\w+)\([^;{]+\)\n\{\n(.*?)^\}", native + "\n" + header, re.M | re.S)}
    mapping = {}

    def bind(op, signature, attributes="", *, target=None, factory=False):
        target = target or op
        symbol = "xl6SshIo" + target
        name = "xrtSshChannelIo" + op
        line = ("static " if factory else "") + f'extern "{symbol}" @no_raise '
        line += (attributes + " " if attributes else "") + signature
        if line not in methods:
            raise ValueError("missing XSSH channel I/O declaration " + line)
        methods.remove(line)
        redirects = {"Create": "xl6SshIoOpen(channel, config, NULL, out)",
                     "ReceiveAll": "xl6SshIoReceivePrepare(io, stream, recipient, data, length, NULL)"}
        if redirects.get(target, name + "(") not in bodies.get(target, ""):
            raise ValueError("XSSH channel I/O dispatch " + symbol)
        row = mapping.setdefault(name, dict(owner="ChannelIo", symbol=symbol, direct=False, overloads=[]))
        row["overloads"].append(line)

    bind("ConfigInit", "func configInit() as ChannelIoConfig", "@c_output(0,0)", target="Defaults", factory=True)
    for target, pool, slot in (("Open", ", ChannelPool pool", 3), ("Create", "", 2)):
        bind("Init", f"func open(ChannelCore core, ChannelIoConfig config{pool}) as ChannelIo",
             f'@c_ref(0) @c_ref(1) @c_result("owned_view") @factory({slot},0,_dropIo)', target=target, factory=True)
    bind("Clear", "func clear() as ChannelCore", "@c_output(1,0)")
    bind("Writable", "get writable() as c_size", "@c_const(0)")
    for op in ("Readable", "Queued", "SendLimit"):
        bind(op, f"func {op[0].lower() + op[1:]}(c_uint stream) as c_size", "@c_const(0)")
    bind("ReadBuffer", "func readBuffer(c_uint stream, func(ChannelInput) as bool inspect) as bool",
         '@c_const(0) @c_sync_callback(1,-1,0,"last","xlang_xssh_channel_io.h")')
    bind("Read", "func read(c_uint stream, Buffer output) as (c_int, c_size)",
         '@c_span(1,"void*","size_t") @c_outputs(-1,4)')
    bind("Consume", "func consume(c_uint stream, c_size size) as c_int")
    for kind in ("bytes", "Buffer"):
        bind("Write", f"func write(c_uint stream, {kind} data) as c_int", '@c_span(1,"const void*","size_t")')
        for target, extra, attr in (("ReceivePrepare", ", WireRange range", " @c_ref(3)"), ("ReceiveAll", "", "")):
            bind("ReceivePrepare", f"func receivePrepare(c_uint stream, c_uint recipient, {kind} data{extra}) as c_int",
                 '@c_span(2,"const void*","size_t")' + attr, target=target)
    for suffix in ("Borrow", "Ref", "Take", "Buffer"):
        param = "ChannelChain chain" if suffix == "Buffer" else "ChannelBlock block"
        bind("Write" + suffix, f"func write{suffix}(c_uint stream, {param}) as c_int")
    bind("SendPrepare", "func sendPrepare(c_uint stream, Buffer output, c_size position=0) as (c_int, WireRange, c_size)",
         '@c_span(1,"void*","size_t") @c_outputs(-1,5,6)')
    for op in ("ReceiveCommit", "ReceiveAbort", "SendCommit", "SendAbort"):
        bind(op, f"func {op[0].lower() + op[1:]}() as c_int")
    if set(mapping) != set(channel_io(table["functions"])) or any(
        not re.search(r'xl6SshIo(Snapshot|Pending(Bytes)?|Confirm|Fail|Accept|Reject|(Adjust|Eof|Close)(Send|Receive))"',
                      line) for line in methods
    ):
        raise ValueError("unexpected XSSH channel I/O mapping")
    verify_ownership(source, " ".join(native.split()), bodies)
    return mapping, constants


def verify_ownership(source, native, bodies):
    for kind in ("Block", "Chain", "Pool", "Io"):
        if (f'@lifetime("owned") @policy("xl6Ssh{kind}Policy")' not in source
                or f".Destroy = destroy{kind}, .DestroyUnadopted = destroy{kind}" not in native):
            raise ValueError("XSSH ownership policy " + kind)
    required = {
        "Open": ["state->channel = *channel;", "pool ? xl6SshPoolAcquire(pool) : NULL",
                 "if (pool && !native)", "xrtSshChannelIoInit(&state->io, native, &state->channel, config)"],
        "Clear": ["xrtSshChannelIoClear(&state->io); consumeBorrows(&state->borrows[0], SIZE_MAX); "
                  "consumeBorrows(&state->borrows[1], SIZE_MAX); xl6SshPoolDrop(state->pool);"],
        "ReadBuffer": ["return buffer && inspect && inspect(buffer, context);"],
        "WriteBorrow": ["stream > XSSH_CHANNEL_IO_STDERR", "xrtRefRetain(&block->refs)",
                        "end - list->tracked", "list->tracked = end;"],
        "WriteRef": ["xrtRefRetain(&block->refs)", "releaseBlock, block);",
                     "if (code != XSSH_OK || !block->size) xl6SshBlockDrop(block);"],
        "WriteTake": ["if (count != 2) return XSSH_ERROR_STATE;",
                      "if (code == XSSH_OK && block->size) { block->taken = true; block->data = NULL; block->size = 0;"],
        "ReceivePrepare": ["if (!xl6SshMessagePayload(data, length, range, &payload)) return XSSH_ERROR_ARGUMENT;"],
        "ReceiveCommit": ["!beginCommit(state, XSSH_CHANNEL_IO_PENDING_RECEIVE)", "if (code != XSSH_OK) restoreBefore(state);"],
        "SendCommit": ["!beginCommit(state, XSSH_CHANNEL_IO_PENDING_SEND)",
                       "if (code == XSSH_OK) consumeBorrows(&state->borrows[stream], count); else restoreBefore(state);"],
    }
    if "return xrtRefRetain(&pool->refs) < 0 ? NULL : pool->pool;" not in native:
        raise ValueError("XSSH pool acquisition")
    if ("if (entry == &list->local) entry->block = NULL; else xrtFree(entry);" not in native
            or native.count("freeBorrow(list, entry);") != 3):
        raise ValueError("XSSH embedded borrow lifetime")
    for key, checks in required.items():
        if not all(item in bodies[key] for item in checks):
            raise ValueError("XSSH channel I/O lifetime " + key)
    if ('@scope("XL6SshIoScope")' not in source or 'class ChannelInput @header("xlang_xssh_channel_io.h") '
            '@lifetime("callback")' not in source or ".CallBegin = beginIo, .CallEnd = endIo, .Busy = busyIo" not in native
            or native.count("if (!idleIo(state)) return XSSH_ERROR_STATE;") != 10
            or "memcpy(&state->channel, &state->io.ChannelAfter, sizeof(state->channel));" not in native
            or "memcpy(&state->channel, &state->io.ChannelBefore, sizeof(state->channel));" not in native):
        raise ValueError("XSSH channel I/O scope or commit isolation")
