"""Audit the scoped views and retained observer used by the XSSH channel collection."""

import re


def channels(items):
    return {name: rows for name, rows in items.items() if "if defined(XSSH_FEATURE_CHANNELS)" in rows[0]["guards"]}


def channels_mapping(package, table):
    language = (package / "src/channels.xl").read_text(encoding="utf8")
    native = (package / "native/channels.c").read_text(encoding="utf8")
    header = (package / "include/xlang_xssh_channels.h").read_text(encoding="utf8")
    constants = {key: int(row["declaration"].split()[2].removesuffix("u"))
                 for key, (row,) in channels(table["macros"]).items()}
    if sorted(line for line in language.splitlines() if line.startswith("export const")) != sorted(
            f"export const c_uint {k} = {v}" for k, v in constants.items()):
        raise ValueError("channel collection limits")
    config = channels(table["records"])["xsshchannelsconfig"][0]
    types = {"size_t": "c_size", "uint32": "c_uint", "xsshchannelioconfig": "ChannelIoConfig"}
    fields = [f"    {types[t]} {name}" for t, name in (item.split() for item in config["fieldDeclarations"])]
    if ('export extern "xsshchannelsconfig" struct ChannelsConfig @header("xlang_xssh_channels.h")\n'
            + "\n".join(fields) + "\nend" not in language):
        raise ValueError("channel configuration layout")
    proc, = channels(table["callbacks"])["xsshchannelsremovedproc"]
    if (" ".join(proc["declaration"].split()) !=
            "typedef void (*xsshchannelsremovedproc)( xsshchannels* pChannels, uint32 iLocal, ptr pUserData );"
            or "export typedef ChannelRemoved = func(c_uint)" not in language):
        raise ValueError("channel observer signature")
    classes = {name: [s.strip() for s in body.splitlines()] for name, body in re.findall(
        r'^export extern "[^"]+" class (\w+) .*?\n(.*?)^end$', language, re.M | re.S)}
    adapters = {name: " ".join(body.split()) for name, body in re.findall(
        r"^(?:static inline )?\w+ xl6SshChannels(\w+)\([^;{]+\)\n\{\n(.*?)^\}", native + "\n" + header, re.M | re.S)}
    mapping = {}

    def check(key, signature, target=None, owner="Channels", factory=False):
        target = target or key
        direct = key == "ReplyReserve"
        upstream = "xrtSshChannel" + ("" if direct else "s") + key
        symbol = upstream if direct else "xl6SshChannels" + target
        line = ("static " if factory else "") + f'extern "{symbol}" @no_raise ' + signature
        if line not in classes[owner]:
            raise ValueError("channel collection declaration " + symbol)
        dispatch = {"Create": "xl6SshChannelsWithPool(config, NULL, output)",
                    "AcceptAll": "xl6SshChannelsAccept(channels, input, length, NULL, local)",
                    "StopObserving": "xl6SshChannelsOnRemoved(channels, NULL, NULL, NULL)"}
        if not direct and dispatch.get(target, upstream + "(") not in adapters.get(target, ""):
            raise ValueError("channel collection native dispatch " + target)
        mapping.setdefault(upstream, dict(owner=owner, symbol=symbol, direct=direct, overloads=[]))["overloads"].append(line)

    check("ConfigInit", "@c_output(0,0) func configInit() as ChannelsConfig", "Defaults", factory=True)
    for target, arg, slot in (("WithPool", ", ChannelPool pool", 2), ("Create", "", 1)):
        check("Init", f'@c_ref(0) @c_result("owned_view") @factory({slot},0,_dropChannels) '
              f'func init(ChannelsConfig config{arg}) as Channels', target, factory=True)
    check("OnRemoved", '@c_owned_callback(0,-1,"XL6SshRemovedOwner",0) @c_result("bool_status") '
          'func onRemoved(ChannelRemoved notify)')
    check("OnRemoved", '@c_result("bool_status") func stopObserving()', "StopObserving")
    check("Clear", '@c_result("bool_status") func clear()')
    check("Count", "@c_const(0) get count() as c_size")
    check("Open", "@c_outputs(-1,1) func open() as (c_int, c_uint)")
    for kind in ("bytes", "Buffer"):
        check("Accept", '@c_span(0,"const void*","size_t") @c_ref(1) @c_outputs(-1,4) '
              f'func accept({kind} input, WireRange range) as (c_int, c_uint)')
        check("Accept", '@c_span(0,"const void*","size_t") @c_outputs(-1,3) '
              f'func accept({kind} input) as (c_int, c_uint)', "AcceptAll")
    check("Get", '@c_sync_callback(1,-1,0,"last","xlang_xssh_channels.h") '
          'func visit(c_uint local, func(ChannelRef) as bool inspect) as bool')
    check("ConstGet", "@c_const(0) @c_outputs(2,3) func lookup(c_uint local) as (bool, ChannelInfo)")
    check("ReplyReserve", "func reserveReplies(c_size capacity) as c_int", owner="ChannelRef")
    check("Remove", "func remove(c_uint local) as bool")
    check("Discard", "func discard(c_uint local) as bool")
    check("Resolve", "@c_outputs(2,3,4) func resolve(c_uint local) as (bool, ChannelCore, c_size)")
    check("IterBegin", '@c_sync_callback(0,-1,0,"last","xlang_xssh_channels.h") '
          'func iterate(func(ChannelIterator) as bool inspect) as bool')
    check("IterNext", "@c_outputs(1,2,3) func next() as (bool, c_uint, ChannelInfo)", owner="ChannelIterator")
    check("IterEnd", "func finish() as bool", owner="ChannelIterator")
    if set(mapping) != set(channels(table["functions"])):
        raise ValueError("unexpected channel collection operations")
    for kind, name in (("xsshchannel", "ChannelRef"), ("xsshchannelsiter", "ChannelIterator")):
        if f'export extern "{kind}*" class {name} @header("xlang_xssh_channels.h") @lifetime("callback")' not in language:
            raise ValueError("unscoped channel view " + kind)
    required = [
        "if (channels->active || !channels->native.Initialized)",
        ".CallBegin = beginChannels, .CallEnd = endChannels, .Busy = busyChannels,",
        ".TraceRaw = traceChannels, .Destroy = destroyChannels, .DestroyUnadopted = destroyChannels",
        "visit(channels->observer.owner.reference, context)", "if (!owner->Hold(owner->reference.Data)) return false;",
        "if (!xrtOwnershipMutationBegin(&mutation))", "if (installed) channels->observer = next;",
        "return releaseObserver(&retired.owner) && ended && installed;",
        "if (!xl6SshChannelsStopObserving(channels)) return false;",
        "if (channels->native.Initialized) xrtSshChannelsClear(&channels->native); xl6SshPoolDrop(channels->pool);",
        "pool ? xl6SshPoolAcquire(pool) : NULL", "if (iterator.Active) xrtSshChannelsIterEnd(&iterator);",
        "if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT;",
        "*core = *found ? *state : (xsshchannelcore){0};", "result->Core = channel->Core;",
    ]
    code = " ".join(native.split())
    if not all(item in code for item in required) or '@scope("XL6SshChannelsScope")' not in language:
        raise ValueError("channel collection lifetime mismatch")
    return mapping, constants
