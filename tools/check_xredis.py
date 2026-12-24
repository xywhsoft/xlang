"""Audit all xredis declarations and run the RESP codec, TCP and TLS clients with xl."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess

from check_xhttp_client import BINDINGS, verify
from check_xjwt import ROOT, run, sha256
from inventory_xrt_extlibs import BASELINE, DEFAULT_OUT, inventory, render
from snapshot_xrt_extlibs import read_blobs
from stage_xjwt_dynamic import write_text, xrt_imports
from xrt_declaration_probe import declaration_probe, field_names


PACKAGE = BINDINGS / "xredis"
HOST = ROOT / "src/runtime/xl6_host_xrt_symbols.h"
CONTRACTS = {"compat_contract": "xredis legacy RESP2 values, prefixes and limits passed",
             "compat_allocations": "xredis legacy codec allocation recovery passed",
             "compat_commands": "xredis legacy stream commands, server errors and abort passed",
             "cluster_client_worker": "xredis managed Cluster worker rejected a synchronous call before admission",
             "cluster_client_policy": "xredis managed Cluster admission, synchronous wait, cancellation and shutdown passed",
             "cluster_client_redirects": "xredis managed Cluster transient ASK, MOVED refresh, copied input and retained results passed",
             "cluster_client_threads": "xredis managed Cluster concurrent sync callers and cross-engine close passed",
             "cluster_client_allocations": "xredis managed Cluster construction, async and sync rollback and occupied requests passed",
             "cluster_refresh_policy": "xredis Cluster refresh coalescing, denied seed rotation and typed close passed",
             "cluster_refresh_allocations": "xredis Cluster refresh allocation rollback, copied seed and occupied request passed",
             "cluster_refresh_race": "xredis Cluster concurrent join, close during authorization and independent retirement passed",
             "cluster_refresh_snapshot": "xredis Cluster stale snapshot, failed refresh, native stop and retained map passed",
             "cluster_nodes": "xredis Cluster node policy, cache hits, native routes and retirement passed",
             "cluster_node_policy": "xredis Cluster node authorization failure, recursion, callback expiry and close passed",
             "cluster_node_allocations": "xredis Cluster cache allocation rollback, selected pool retry and retained metadata passed",
             "cluster_node_race": "xredis Cluster simultaneous authorizations, capacity fence and physical close passed",
             "cluster_node_replica": "xredis Cluster primary and replica profiles, READONLY and separate retirement passed",
             "cluster_slots": "xredis binary slots, hash tags and redirect classes passed",
             "cluster_topology": "xredis SHARDS and SLOTS, range lookup and retained node views passed",
             "cluster_failures": "xredis topology bounds, ownership rollback and invalid indices passed",
             "cluster_handoff": "xredis topology handoff and final release on another worker passed",
             "cluster_allocations": "xredis topology allocation rollback, lookup and delayed host copy passed",
             "cluster_route": "xredis MOVED, adjacent ASKING, final control rejection and retained native results passed",
             "cluster_route_failures": "xredis Cluster provider lifetime, reentry, terminal cases and bounded waits passed",
             "cluster_route_stop": "xredis Cluster in-flight cancellation, redirect limits and non-replay passed",
             "cluster_route_allocations": "xredis Cluster route argument rejection, factory rollback and snapshot retry passed",
             "command_contract": "xredis binary command and prefix checks passed",
             "command_failures": "xredis command errors and retry passed",
             "command_allocations": "xredis allocation recovery passed",
             "reply_contract": "xredis owned replies, metadata, scalar forms and lifetimes passed",
             "reply_handoff": "xredis immutable handoff and final release passed",
             "reply_failures": "xredis terminal errors, limits, EOF and recovery passed",
             "reader_contract": "xredis event pause, scoped data and reentry passed",
             "reader_failures": "xredis callback errors, protocol and reset passed",
             "reply_allocations": "xredis readers and replies allocation recovery passed",
             "pubsub_contract": "xredis PubSub wire commands, event families and contextual PONG passed",
             "pubsub_failures": "xredis PubSub bounds, atomic writes, malformed events and closed replies passed",
             "pubsub_allocations": "xredis PubSub input pins, partial output rollback and retries passed",
             "subscriber_contract": "xredis subscriber duplicate ACKs, shared notifications, FIFO batches and closed queue passed",
             "subscriber_failures": "xredis subscriber mode rejection, registry rollback and close notifications passed",
             "subscriber_allocations": "xredis subscriber adoption, epoch, command and batch allocation recovery passed",
             "sentinel_reentry": "xredis Sentinel discovery rejects recursive use and close",
             "sentinel_allocations": "xredis Sentinel allocation rollback and notification lifetime passed",
             "sentinel_callbacks": "xredis Sentinel callback lifetime and exception before and after connect passed",
             "sentinel_contract": "xredis Sentinel seed fallback, role verification and one-shot handoff passed",
             "sentinel_failures": "xredis Sentinel bounds, deadlines, wire rejection and cancellation passed",
             "sentinel_pool_failures": "xredis Sentinel pool admission, retain in notify and final cleanup passed",
             "sentinel_pool": "xredis Sentinel pool role gate, switch hints and no replay passed",
             "tracking_contract": "xredis tracking event passed",
             "tracking_order": "xredis tracking sequence, adjacent caching outcomes and transferred pushes passed",
             "tracking_failures": "xredis tracking prefix limits, caching cancellation and late FIFO drain passed",
             "tracking_allocations": "xredis observation and adjacent query allocation rollback passed",
             "role_contract": "xredis ROLE shapes, bounds, cursor retention and exhaustion passed",
             "role_client": "xredis ROLE admission, identity checks and setup barriers passed",
             "role_allocations": "xredis ROLE allocation and cursor restart after a failed name copy passed",
             "session_contract": "xredis session reconnection, generation isolation, incremental edits and callback retirement passed",
             "session_failures": "xredis session factory retry, exclusive claim, late references and callback expiry passed",
             "session_callbacks": "xredis session factory, notification and drop exception delivery passed",
             "session_allocations": "xredis session allocation rollback, callback transfer and intent recovery passed",
             "subscriptions_contract": "xredis subscription edits, isolated snapshots and bounded replay passed",
             "subscriptions_failures": "xredis subscription limits, stale recovery, cancellation and retained server errors passed",
             "subscriptions_allocations": "xredis atomic subscription edits, snapshot copies and replay allocation recovery passed",
             "client_contract": "xredis sync, async, pipeline, push and independent references passed",
             "client_init": "xredis managed negotiation, fallback and setup barrier passed",
             "client_failures": "xredis admission, cancellation, stale replies and last owner passed",
             "client_allocations": "xredis client allocation rollback and retained results passed",
             "client_dial": "xredis dial options, fallback and HELLO passed",
             "client_dial_failures": "xredis dial rejection, setup timeout and last owner passed",
             "client_dial_allocations": "xredis dial allocation rollback and resolver ownership passed",
             "transaction_contract": "xredis transaction FIFO, binary snapshot, DISCARD and EXEC passed",
             "transaction_failures": "xredis transaction admission, cancellation and immutable certainty passed",
             "transaction_allocations": "xredis transaction allocation rollback and retained queue error passed",
             "watch_contract": "xredis WATCH isolation, conflict, UNWATCH and physical reuse passed",
             "tls_contract": "xredis TLS six factories, names, setup and identity retention passed",
             "tls_failures": "xredis TLS rejection, deadline, authentication failures and physical close passed",
             "tls_allocations": "xredis TLS allocation rollback and retry passed",
             "pool_contract": "xredis pool acquisition, FIFO, physical return and retirement passed",
             "pool_shared": "xredis shared pool quota, selection and ASKING outcomes passed",
             "sync_wire": "xredis synchronous leases, watched commit, shared queries and tracking passed",
             "pool_sessions": "xredis leased WATCH and transaction barriers passed",
             "pool_connect": "xredis private pool factory, backoff, replacement and drop passed",
             "pool_connect_failures": "xredis pool rejection, outage deadlines, cancellation and shutdown passed",
             "pool_factory_lifetime": "xredis expired attempts and exception-safe client transfer passed",
             "pool_allocations": "xredis pool creation, acquisition and factory rollback passed"}
EXAMPLES = {"compat_arguments": "cover bytes 3",
            "compat_replies": "answer 42",
            "compat_stream": "color blue",
            "cluster_managed": "accepted\ntimed out before routing",
            "cluster_bootstrap": "map generation 1\ncolor is blue",
            "cluster_coalesce": "started 1 joined 1\nboth timed out",
            "cluster_snapshot": "generation 1 port 6379\nassigned slots 16384",
            "cluster_permissions": "no time left\ncheck port 6381\ndenied 1 created 0",
            "cluster_reuse": "created 1 hits 1\ncache closed",
            "cluster_tags": "profile 15880 orders 15880\nwhole key 976",
            "cluster_redirect": "MOVED 15880 refresh map\nASK 15880 same host port 6382",
            "cluster_shards": "slot 15880 primary port 6381\nslot 1 unassigned",
            "cluster_policy": "check slot 15880 port 6381\ndenied before send, attempts 0",
            "sentinel_seeds": "seed 0 unreachable\nseed 1 authentication failed\nstopped after 2 seeds",
            "sentinel_handoff": "verified primary port 6379\nPING on transferred connection",
            "sentinel_switch": "generation 1 port 6101\ngeneration 2 port 6102",
            "ping": "PING 14", "binary_set": "SET 31", "read_reply": "payload bytes 5",
            "read_events": "payload bytes 5", "reply_pipeline": "sum 83", "reply_map": "k 1\nk 2",
            "pubsub_message": "weather rain", "pubsub_ping": "PING -> PONG\necho bytes 0",
            "subscriber_weather": "weather rain",
            "tracking_keys": "invalidate key bytes 3\ninvalidate key bytes 0",
            "tracking_sequence": "reply 1 invalidation 2\ndiscard old value",
            "role_replicas": "primary offset 12\nreplica port 6380 offset 11",
            "subscription_session": "generation 1 revision 1\ngeneration 2 revision 1",
            "subscriptions": "first channel weather\nchannels now 2",
            "subscription_replay": "restored 1",
            "client_ping": "PING -> PONG", "client_hello": "HELLO 3", "dial_localhost": "localhost PING succeeded",
            "transaction": "EXEC returned PONG", "watch": "WATCH closed and reusable",
            "tls_localhost": "verified localhost HELLO 3", "pool_lease": "one connection, two leases",
            "shared_pool": "shared PING and ECHO completed", "pool_refill": "one slot, two connections"}


MODULES = ("COMMAND", "READER", "REPLY", "CLIENT", "DIAL", "TRANSACTION", "WATCH", "TLS", "TLS_AUTH",
           "POOL", "POOL_TRANSACTION", "POOL_WATCH", "POOL_ASKING", "POOL_SHARED", "POOL_SHARED_ASKING",
           "POOL_CONNECT", "POOL_SHARED_CONNECT", "PUBSUB", "SUBSCRIBER", "SUBSCRIBER_NOTIFY", "SUBSCRIPTIONS",
           "SUBSCRIPTION_SESSION", "TRACKING", "ROLE", "ROLE_CLIENT",
           "SENTINEL", "SENTINEL_POOL", "SENTINEL_EVENTS", "CLUSTER_TOPOLOGY", "CLUSTER_ROUTE", "CLUSTER_NODES",
           "CLUSTER_REFRESH", "CLUSTER_CLIENT", "CLUSTER_CLIENT_SYNC")
TLS_MODULES = {"XRT_MODULE_TLS_" + part for part in (
    "STREAM", "CLIENT_AUTH", "CLIENT_RESUME", "RECORD_AES", "RECORD_CHACHA", "SCHEDULE_SHA256",
    "SCHEDULE_SHA384", "KEY_EXCHANGE_X25519", "KEY_EXCHANGE_P256", "KEY_EXCHANGE_P384")}
STREAM_FIELDS = ("ReadSize", "ReadLimit", "WriteHighWater", "WriteLowWater", "WriteLimit",
                 "ConnectTimeout", "ReadMode", "NoDelay", "KeepAlive", "SendBuffer", "ReceiveBuffer")


def selected(items):
    guards = {f"if defined(XREDIS_FEATURE_XREDIS_{module})" for module in MODULES}
    return {name: rows for name, rows in items.items() if guards.intersection(rows[0]["guards"])}


def dial_contract(language, adapter):
    if any(part not in adapter for part in (
            "xl6NetAddressListHandlePolicyV1Get()", "xl6NetResolverHandlePolicyV1Get()",
            "owner->Resource = xl6ExecutionResourceRetainV1(resource)", "reserveResolver(endpoint.Remote.raw)",
            "xl6ExecutionResourceReleaseV1(owner->Resource)", "xredisClientClosed(*result)",
            "finishResolver(&(*result)->Native, owner, &scope, connected)",
            "xrtFutureWatchInit(&owner->Watch, resolverClosed, dropResolver, owner)",
            "xrtFutureWatchAdd(closed, &owner->Watch)", "if (added == XFUTURE_WATCH_PENDING) owner = NULL",
            "if (owner) dropResolver(owner)", "xrtFutureDestroy(closed)",
            "xl6RedisClientDial(engine, resolver, host, port, affinity, config, NULL, dial,",
            "xl6RedisClientDialAddresses(engine, addresses, affinity, config, NULL, dial,")):
        raise ValueError("review Redis dial ownership and defaults")
    for method, base in (("dial", 5), ("dialAddresses", 3)):
        target = "xl6RedisClient" + method[0].upper() + method[1:]
        rows = re.findall(rf'^    static extern "(\w+)" (.*) func {method}\((.*)\) as Client$', language, re.M)
        masks = set()
        for symbol, attributes, args in rows:
            config, init, policy = mask = tuple(name in args for name in ("ClientConfig ", "ClientInitConfig ",
                                                                           "ClientDialConfig "))
            masks.add(mask)
            expected = ["@no_raise"]
            if method == "dial":
                expected.append("@c_text_view(2)")
            if not config:
                expected.append(f'@c_null({base},"const xredisclientconfig*")')
            refs = config + init + policy
            expected.extend(f"@c_ref({base + index})" for index in range(refs))
            if not policy:
                expected.append(f'@c_null({base + 1 + init},"const xredisclientdialconfig*")')
            if init:
                expected.extend(f"@c_bytes_view({base + refs + index})" for index in range(3))
            expected.extend(['@c_result("owned_view")', f"@factory({base + (6 if init else 2)},0,_releaseClient)"])
            if symbol != target + ("" if init else "Default") or attributes != " ".join(expected):
                raise ValueError(f"review Redis {method} config, views and ownership")
        if len(rows) != 8 or len(masks) != 8:
            raise ValueError(f"incomplete Redis {method} overloads")


def transaction_contract(language, adapter):
    for name, poll in (("TransactionRequest", "Transaction"), ("WatchRequest", "WatchStart")):
        body, = re.findall(rf'class {name} .*?^end$', language, re.S | re.M)
        if (f'@policy("xl6Redis{name}Policy")' not in body or f'xl6Redis{poll}Poll' not in body
                or f'@factory(0,0,_destroy{name})' not in body or 'func reply() as Reply?' not in body):
            raise ValueError(f"review Redis {name} lifetime")
    for required in ("if (widths[i] > argc - offset)", "if (offset == argc) return commands;",
                     "if (count > XREDIS_TRANSACTION_COMMANDS_MAX)",
                     "xl6RedisReplyRetain(result->QueueError, output)", "xredisWatchRetain(result->Watch)",
                     "offsetof(xredistransactionresult, Request) == 0", "offsetof(xrediswatchresult, Request) == 0",
                     "xredisWatchRelease(raw)", "xredisWatchClosed(watch)"):
        if required not in adapter:
            raise ValueError(f"review Redis transaction bounds or ownership: {required}")
    for method, config, index in (("Transaction", "transaction", 5), ("Watch", "watch", 3)):
        for suffix in ("", "Async"):
            symbol = f"xl6RedisClient{method}{suffix}"
            full, = re.findall(rf'^    extern "{symbol}" .+$', language, re.M)
            default, = re.findall(rf'^    extern "{symbol}Default" .+$', language, re.M)
            if (f"@c_ref({index - 1})" not in full
                    or f'@c_null({index},"const xredis{config}config*")' not in default
                    or f"#define {symbol}Default {symbol}\n" not in adapter):
                raise ValueError(f"review Redis {symbol} configuration")
    if (language.count('@c_array_group(3,2,1,"size_t",3) @c_array_input(3,0,"const size_t*","value")') != 6
            or adapter.count("if (commands != local) xrtFree(commands);") != 5
            or adapter.count("commandViews(args, argc, widths, count, local)") != 4):
        raise ValueError("review Redis transaction descriptors")


def tls_contract(language, adapter):
    for token in ('visitNativeTls(xrtValueObjectGet(engine, XRT_STR_LITERAL("handle")), context, remote,',
                  "xl6ForeignNetClientVisitV1(engineHandle,",
                  "xrtValueObjectGet(context, key), visit, call)", "xl6TlsIdentityHandlePolicyV1Get()",
                  "call->Identity = signer.raw;", "xl6NativeHandleAccessEndV1(&signer)",
                  "owner = reserveResolver(endpoint.raw)", "finishResolver(call->Result, owner, &scope, accepted)",
                  "tls->Session.ServerName = call->ServerName;", "tls->Session.VerifyName = call->VerifyName;",
                  "xrtTlsClientAuthConfigInitV1(&auth)", "options->Size, call->Identity, options->MaxCertificates",
                  "options->MaxCertificateBytes, options->MaxTranscriptBytes, options->RequireCertificate"):
        if token not in adapter:
            raise ValueError(f"review Redis TLS lifetime or configuration: {token}")
    for record, names in {
            "XL6RedisTlsStreamConfig": "HandshakeTimeout CloseTimeout AsyncBytesLimit AsyncCountLimit AsyncBatch",
            "XL6RedisClientTlsAuthConfigV1": "Size MaxCertificates MaxCertificateBytes MaxTranscriptBytes RequireCertificate"
    }.items():
        fields, = re.findall(rf'^export extern "{record}" struct [^\n]+\n(.*?)^end$', language, re.M | re.S)
        if re.findall(r"^    \w+ (\w+)$", fields, re.M) != names.split():
            raise ValueError(f"review Redis TLS settings: {record}")
    for route, receiver, policy in (("Connect", "remote", "NetAddress"), ("Dial", "resolver", "NetResolver"),
                                    ("DialAddresses", "addresses", "NetAddressList")):
        for auth in (False, True):
            suffix = "Tls" + ("Auth" if auth else "") + route + ("V1" if auth else "")
            symbol = "xl6RedisClient" + suffix
            method = "t" + suffix[1:]
            identity = "identity" if auth else "NULL"
            if (f"visitTls(engine, context, {receiver}, xl6{policy}HandlePolicyV1Get(), {identity}," not in adapter
                    or f"&call, visit{suffix}, result)" not in adapter
                    or f"return xredisClient{suffix}(engine, call->Remote," not in adapter):
                raise ValueError(f"review Redis TLS route: {suffix}")
            variants = set()
            for entry, attrs, params in re.findall(
                    rf'^    static extern "({symbol}(?:Default)?)" @no_raise (.*) func {method}\((.*)\) as Client$',
                    language, re.M):
                config, init = "ClientConfig config" in params, "ClientInitConfig init" in params
                variants.add((config, init))
                expected = []
                args = params.split(", ")
                for i, param in enumerate(args):
                    if param.startswith("string "):
                        expected.append(f"@c_text_view({i})")
                    elif param.startswith("bytes "):
                        expected.append(f"@c_bytes_view({i})")
                    elif param.startswith("Client"):
                        expected.append(f"@c_ref({i})")
                    elif param == "uint64 affinity" and not config:
                        expected.append(f'@c_null({i + 1},"const xredisclientconfig*")')
                expected.extend(['@c_result("owned_view")', f'@factory({len(args) + int(not config)},0,_releaseClient)'])
                if (entry != symbol + ("" if init else "Default") or attrs != " ".join(expected)
                        or ("ClientTlsAuthConfigV1 auth, TlsIdentity identity" in params) != auth
                        or 'ClientTlsConfig tls, TlsClientContext context' not in params
                        or 'string serverName="", string verifyName=""' not in params):
                    raise ValueError(f"review Redis TLS factory: {method}")
            if len(variants) != 4:
                raise ValueError(f"missing Redis TLS variants: {method}")


def client_contract(language, adapter):
    for native, record in (("xnetstreamconfig", "XL6RedisStreamConfig"), ("xtlsstreamconfig", "XL6RedisTlsStreamConfig")):
        if f"typedef {native} {record};" not in adapter.splitlines():
            raise ValueError(f"review Redis network alias {record}")
    tls_contract(language, adapter)
    dial_contract(language, adapter)
    transaction_contract(language, adapter)
    # Distinguish native close (a request) from releasing one retained owner.
    if any(part not in adapter for part in (
            "xrtAtomic32FetchAdd(&client->Owners, 1, XMEMORY_RELAXED)",
            "xrtAtomic32FetchSub(&client->Owners, 1, XMEMORY_ACQ_REL) == 1",
            "xredisClientClose(native);", "xredisClientRelease(native);",
            "xl6NetEngineHandlePolicyV1Get()", "xl6NetAddressHandlePolicyV1Get()",
            "xl6ExecutionResourceEnterV1(", "xl6ExecutionResourceLeaveV1(",
            "xl6RedisReplyRetain(result->Reply, output)", "xl6RedisReplyRetain(result->Hello, output)",
            "xrtSetErrorTake(xrtErrorRef(error))", "xrtFutureDestroy(request->Future)")):
        raise ValueError("review Redis client ownership")
    for method in ("Call", "CallAsync"):
        if (f"xredisClient{method}(client->Native, args, count, timeout, &request->Future)" not in adapter
                or adapter.count("if (!prepareRequest(request))") != 10
                or adapter.count("if (status == XREDIS_ADMISSION_ERROR) request->AdmissionError = xrtTakeError()") != 10):
            raise ValueError("review Redis request admission")
    if (language.count('@c_array_group(1,0,1,"size_t",1) @c_array_record(1,"xbytesview")') != 16
            or language.count('@factory(1,0,_releaseReply)') != 7
            or language.count('@factory(4,0,_releaseClient)') != 4
            or language.count('@factory(8,0,_releaseClient)') != 6):
        raise ValueError("review Redis client factories and arrays")
    block, = re.findall(r'^export extern "XL6RedisStreamConfig" struct StreamConfig [^\n]+\n(.*?)^end$', language, re.M | re.S)
    if tuple(re.findall(r"^    \w+ (\w+)$", block, re.M)) != STREAM_FIELDS:
        raise ValueError("review Redis stream settings")
    wait = re.findall(r"^export const c_int (XWAIT_\w+) = (-?\d+)$", language, re.M)
    if wait != [(f"XWAIT_{name}", str(i)) for i, name in enumerate(("ERROR", "OK", "TIMEOUT", "CANCELLED", "CLOSED"), -1)]:
        raise ValueError("review XRT wait results")
    family = re.findall(r"^export const c_uint (XNET_FAMILY_\w+) = (\d+)$", language, re.M)
    if family != [("XNET_FAMILY_UNSPEC", "0"), ("XNET_FAMILY_IPV4", "4"), ("XNET_FAMILY_IPV6", "6")]:
        raise ValueError("review XRT address families")
    return dict(wait + family)


def pool_contract(language, client, unit):
    adapter = client + "\n" + unit
    for part in ('#include "pool.inc"', "if (!xrtAtomic32Load(&client->Pooled, XMEMORY_ACQUIRE)) xredisClientClose(native)",
                 "xrtAtomic32Store(&clients[i]->Pooled, 1, XMEMORY_RELEASE)", "input->Members[i] = clients[i]->Native",
                 "if (slot->Pending || slot->Selected || slot->Selecting)", "slot->Pending = input->Owner", "xl6RedisPoolRelease(slot->Pending)",
                 "xrtAtomic32FetchSub(&pool->Owners, 1, XMEMORY_ACQ_REL) == 1", "xredisPoolClose(native)",
                 "xredisPoolRelease(native)", "xredisLeaseRelease(raw)", "xl6RedisLeaseRetain(result->Lease, output)",
                 "offsetof(xredisaskingresult, Query) == 0", "xl6RedisReplyRetain(result->Control.Reply, output)",
                 "raiseCause(result->Control.Cause)", "requestResult(&result->Query), requestResult(&result->Control)"):
        if part not in adapter:
            raise ValueError(f"review pool lifecycle: {part}")
    if (unit.count("xl6RedisPoolRelease(slot->Pending)") != 2
            or unit.count("if (!prepareRequest(request))") != 14
            or unit.count("if (status == XREDIS_ADMISSION_ERROR) request->AdmissionError = xrtTakeError()") != 14
            or unit.count("commandViews(args, argc, widths, count, local)") != 2
            or unit.count("if (commands != local) xrtFree(commands);") != 2
            or language.count('@c_array_group(1,0,1,"size_t",1) @c_array_record(1,"xbytesview")') != 16
            or language.count('@factory(1,0,_releaseReply)') != 2):
        raise ValueError("review pool request projections")
    for name in ("Lease", "LeaseClosed", "AskingRequest", "LeaseRequest", "Pool", "SharedPool",
                 "PoolSlot", "SharedPoolSlot"):
        policy = "xl6RedisSharedPoolSlotPolicy = {" if name == "SharedPoolSlot" else f'REDIS_POLICY({name},'
        if f'@policy("xl6Redis{name}Policy")' not in language or policy not in adapter:
            raise ValueError(f"missing Redis {name} lifetime")
    for group in ("Pool", "SharedPool"):
        for default in ("", "Default"):
            symbol = f"xl6Redis{group}Create{default}"
            body, = re.findall(rf'^    static extern "{symbol}" (.+)$', language, re.M)
            if ('@c_array_group(2,2,1,"size_t",3) @c_array_input(2,0,"XL6RedisClient* const*","view_raw")' not in body
                    or not body.endswith(f", {group}Slot result) as c_int")
                    or ('@c_null(4,"const xredispoolconfig*")' if default else "@c_ref(4)") not in body
                    or (default and f"#define {symbol} xl6Redis{group}Create\n" not in adapter)):
                raise ValueError(f"review Redis {group} input")
        if f'@factory(1,0,_drop{group}) func take() as {group}' not in language:
            raise ValueError(f"review Redis {group} transfer")
    for method, config, index in (("Transaction", "transaction", 5), ("Watch", "watch", 3)):
        for suffix in ("", "Async"):
            symbol = f"xl6RedisLease{method}{suffix}"
            full, = re.findall(rf'^    extern "{symbol}" .+$', language, re.M)
            default, = re.findall(rf'^    extern "{symbol}Default" .+$', language, re.M)
            if (f"@c_ref({index - 1})" not in full or f'@c_null({index},"const xredis{config}config*")' not in default
                    or f"#define {symbol}Default {symbol}\n" not in adapter):
                raise ValueError(f"review Redis {symbol} configuration")


def connector_contract(table, language, unit):
    signatures = {
        "xredisclusterauthorizeproc": "typedef bool (*xredisclusterauthorizeproc)(const xredisclusteraddress* Address,ptr Data);",
        "xredisclusterconnectproc": "typedef bool (*xredisclusterconnectproc)(const xredisclusteraddress* Address,"
                                   " xnetengine* Engine,size_t Slot,uint64 Attempt,int64 Timeout,ptr Data,xredisclient** Client);",
        "xredisclusterpoolproc": "typedef xredisclusterpoolstatus (*xredisclusterpoolproc)(const xredisclusteraddress* Address,"
                                  " int64 Remaining, ptr Data, xredispool** Pool);",
        "xredissentinelseedconnect": "typedef xredissentinelstatus (*xredissentinelseedconnect)(xnetengine* Engine,"
                                      "size_t Seed,int64 Timeout,ptr Data,xredisclient** Client);",
        "xredissentinelmasterconnect": "typedef xredissentinelstatus (*xredissentinelmasterconnect)(xnetengine* Engine,"
                                        "const xredissentinelendpoint* Endpoint,int64 Timeout,ptr Data,xredisclient** Client);",
        "xredissentinelpoolnotify": "typedef void (*xredissentinelpoolnotify)(xredispool* Pool,"
                                     "const xredissentinelpoolinfo* Info,ptr Data);",
        "xredissubscriptionsessionconnect": "typedef bool (*xredissubscriptionsessionconnect)(xnetengine* Engine,"
                                            "uint64 Attempt, int64 Timeout,ptr Data,xredisclient** Client);",
        "xredissubscriptionsessionnotify": "typedef void (*xredissubscriptionsessionnotify)(xredissubscriptionsession* Session,"
                                           " const xredissubscriptionsessioninfo* Info,ptr Data);",
        "xredissubscriptionsessiondrop": "typedef void (*xredissubscriptionsessiondrop)(ptr Data);",
        "xredispoolconnectproc": "typedef bool (*xredispoolconnectproc)(xnetengine* Engine, size_t Slot, "
                                 "uint64 Attempt, int64 Timeout, ptr Data, xredisclient** Client);",
        "xredispoolconnectdrop": "typedef void (*xredispoolconnectdrop)(ptr Data);"}
    if selected(table["callbacks"]).keys() != signatures.keys() | {"xredisreadproc"}:
        raise ValueError("review Redis callbacks")
    for name, signature in signatures.items():
        row, = table["callbacks"][name]
        if " ".join(row["declaration"].split()) != signature:
            raise ValueError(f"review {name} signature")
    for token in ("owner->Hold(owner->reference.Data)", "factory->Owner.Drop(factory->Owner.reference.Data)",
                  "status != XREDIS_ADMISSION_ACCEPTED && native->Data", "freeFactory(native->Data)",
                  "factory->Handlers.Drop(factory->Handlers.Data)", "xrtValueRelease(factory->EngineHandle)",
                  "factory->Handlers.Connect(&current, factory->Handlers.Data)", "if (!current.Client) return false;",
                  "*client = current.Client;", "finishResolver(&attempt->Client, owner, &scope, connected)"):
        if token not in unit:
            raise ValueError(f"review connector ownership: {token}")
    if (unit.count("xl6CallbackFailureRecordV1(result)") != 2
            or "export typedef PoolConnectProc = func(PoolConnectAttempt)" not in language
            or "export typedef PoolConnectDrop = func()" not in language
            or language.count('extern "xl6RedisPoolConnectInfo" @no_raise @c_output(1,1) @c_output_size(1,"Size")') != 2):
        raise ValueError("review Redis pool callback projection")
    for group in ("Pool", "SharedPool"):
        for suffix, first in (("", 6), ("Default", 5)):
            symbol = f"xl6Redis{group}Connect{suffix}"
            line, = re.findall(rf'^    static extern "{symbol}" (.+)$', language, re.M)
            for token in (f'{group}Slot result, PoolConnectProc factory, PoolConnectDrop? drop=null) as c_int',
                          '@c_null(3,"const xredispoolconfig*") @c_ref(3)' if suffix else '@c_ref(3) @c_ref(4)',
                          f'@c_pack(6,"XL6RedisPoolHandlers",{first},2)', '@c_pack_callback_group(6,"Data",7)',
                          f'@c_pack_field(6,"Connect",{first},"owned_callback")',
                          f'@c_pack_field(6,"Drop",{first + 1},"owned_callback")',
                          f'@c_owned_callback({first},-1,"XL6RedisPoolOwner",0)',
                          f'@c_owned_callback({first + 1},-1,"XL6RedisPoolOwner",0)'):
                if token not in line:
                    raise ValueError(f"review {symbol}: {token}")
    attempt, = re.findall(r'class PoolConnectAttempt [^\n]+@lifetime\("callback"\)\n(.*?)^end$', language, re.M | re.S)
    if re.findall(r'extern "(\w+)" @c_field get (\w+)\(\) as (\w+)', attempt) != [
            ("Slot", "slot", "c_size"), ("Attempt", "attempt", "uint64"), ("Timeout", "timeout", "int64")]:
        raise ValueError("review Redis pool attempt fields")
    # Every private constructor mirrors the corresponding full client method
    # minus engine and client output. No view may escape to issue commands.
    routes = ("ConnectInit", "Dial", "DialAddresses", "TlsConnect", "TlsDial", "TlsDialAddresses",
              "TlsAuthConnectV1", "TlsAuthDialV1", "TlsAuthDialAddressesV1")
    if attempt.count(" func ") != len(routes):
        raise ValueError("review Redis private factory surface")
    for route in routes:
        line, = [entry for entry in language.splitlines() if f'static extern "xl6RedisClient{route}"' in entry
                 and "ClientConfig config" in entry and "ClientInitConfig init" in entry and "@c_null" not in entry]
        expected = line.replace('static extern "xl6RedisClient', 'extern "xl6RedisAttempt')
        expected = re.sub(r"@c_result.* func ", '@c_result("bool_status") func ', expected)
        expected = re.sub(r"\((\d+)\)", lambda m: f"({int(m[1]) - 1})", expected)
        expected = expected.replace("NetEngine engine, ", "").removesuffix(" as Client")
        body, = re.findall(rf'^bool xl6RedisAttempt{route}\(.*?^\}}', unit, re.M | re.S)
        if (expected not in attempt.splitlines() or "if (!canStartAttempt(attempt)) return false;" not in body
                or "setup.Timeout = attempt->Timeout;" not in body or "&attempt->Client" not in body
                or (f"visit{route})" if route.startswith("Tls") else f"xredisClient{route}(attempt->Engine,") not in body):
            raise ValueError(f"review Redis private {route}")


def pubsub_contract(language, adapter):
    for index, start, count in ((1, 1, 2), (3, 2, 3)):
        spans = (f'@c_array_group({index},{start},1,"size_t",{count}) @c_array_record({index},"xbytesview") '
                 f'@c_array_span_field({index},"Data","Size",0,"const uint8_t*","size_t")')
        if language.count(spans) != 1:
            raise ValueError("review Pub/Sub command inputs")
    if (language.count('@c_const(0)') != 3 or language.count('func pongRead(') != 2
            or any(part not in language for part in (
                '@c_outputs(1,2,3,4,5) @c_output_view(3,"bytes") @c_output_view(4,"bytes") @c_output_view(5,"bytes") '
                'func eventRead(Reply reply) as (c_int,PubSubEvent,bytes?,bytes?,bytes?)',
                '@c_null(1,"const xbytesview*") @c_outputs(2,3,4) @c_output_view(4,"bytes") func pongRead(Reply reply)',
                '@c_bytes_view(1) @c_outputs(2,3,4) @c_output_view(4,"bytes") func pongRead(Reply reply, bytes expected)'))
            or language.count('as (c_int,PubSubEvent,bytes?)') != 2
            or any(part not in adapter for part in (
                'xredisPubSubCommandSize(command, names, count, required)',
                'xredisPubSubCommandWrite(output, capacity, command, names, count, written)',
                'status = xredisPubSubEventRead(reply, &event)', 'status = xredisPubSubPongRead(reply, expected, &event)',
                'xl6RedisPubSubPongRead(reply, &expected, result, output, payload)',
                'if (status == XREDIS_PUBSUB_EVENT)', '.PayloadNode = XREDIS_REPLY_NONE',
                '*channel = *pattern = *payload = (xbytesview){0}', 'return status;',
                '*result = xl6RedisPubSubProject(status, &event, output, channel, pattern, payload)',
                '*result = xl6RedisPubSubProject(status, &event, output, &channel, &pattern, payload)'))):
        raise ValueError("review Pub/Sub event status, owner and optional bytes")


def subscriber_contract(client, subscriber, unit):
    for name in ("SubscriberRequest", "SubscriberReadable", "ReplyBatch"):
        if f'@policy("xl6Redis{name}Policy")' not in subscriber or f'REDIS_POLICY({name},' not in unit:
            raise ValueError("review Redis subscriber ownership")
    readable, = re.findall(r" class SubscriberReadable [^\n]+\n(.*?)^end$", subscriber, re.M | re.S)
    if (set(re.findall(r" func (\w+)\(", readable)) != {"allocate", "waitFor", "raiseAdmissionError", "clear", "close"}
            or subscriber.count('@factory(1,0,_releaseReply)') != 2
            or '@factory(1,0,_destroyReplyBatch)' not in subscriber
            or '#include "subscriber.inc"' not in (PACKAGE / "native/client.c").read_text(encoding="utf8")
            or any(part not in client for part in (
                '@c_null(1,"const xredissubscriberconfig*") @c_output(2,1) func subscriberStart()',
                '@c_ref(0) @c_output(2,1) func subscriberStart(SubscriberConfig config)',
                '@c_output(1,1) @c_output_size(1,"Size") func subscriberInfo() as SubscriberInfo',
                'func subscriberReadable(SubscriberReadable signal)',
                '@c_output(2,1) func subscriberTakeBatch(ReplyBatch batch) as c_size'))):
        raise ValueError("review subscriber compiler bindings")
    if (unit.count("if (!prepareRequest(request))") != 2
            or unit.count("if (status == XREDIS_ADMISSION_ERROR) request->AdmissionError = xrtTakeError()") != 2
            or any(part not in unit for part in (
                "offsetof(xredissubscriberresult, Request) == 0", "*admission = xredisSubscriberStart(client->Native, config)",
                "return *admission != XREDIS_ADMISSION_ERROR", "if (!prepareRequest(signal))",
                "xredisSubscriberReadable(client->Native, &signal->Future)",
                "if (status == XREDIS_ADMISSION_ERROR) signal->AdmissionError = xrtTakeError()",
                "if (!capacity || capacity > (SIZE_MAX - sizeof(**output)) / sizeof(xredisreply*))",
                "size_t count = 0;", "if (!ready && xrtGetError())",
                "xredisSubscriberTakeBatch(client->Native, batch->Replies, batch->Capacity, &count)",
                "batch->Pending = count;", "*output = batch->Replies[batch->Head++];",
                "xredisReplyRelease(batch->Replies[batch->Head++]);", "xl6RedisReplyBatchClear(batch);"))
            or unit.count("if (batch->Pending)") != 2 or unit.count("--batch->Pending;") != 2
            or "xredisReplyRetain(" in unit):
        raise ValueError("review subscriber queue and reference transfer")
    for suffix in ("Command", "CommandAsync"):
        if (f'xredisSubscriber{suffix}(client->Native, command, names, count, timeout, &request->Future)' not in unit
                or ('@c_array_group(2,1,1,"size_t",2) @c_array_record(2,"xbytesview") '
                    '@c_array_span_field(2,"Data","Size",0,"const uint8_t*","size_t") '
                    f'func subscriber{suffix}(c_uint command, array<bytes> names, int count, int64 timeout, '
                    'SubscriberRequest result) as c_int') not in client):
            raise ValueError("review subscriber command admission")


def subscriptions_contract(language, header, unit):
    for name in ("Subscriptions", "SubscriptionSnapshot", "SubscriptionReplay"):
        if f'@policy("xl6Redis{name}Policy")' not in language or f'REDIS_POLICY({name},' not in unit:
            raise ValueError("review subscription ownership")
    if ('#include "subscriptions.inc"' not in (PACKAGE / "native/client.c").read_text(encoding="utf8")
            or '#include "xlang_xredis_subscriptions.h"' not in (PACKAGE / "include/xlang_xredis_client.h").read_text(encoding="utf8")
            or any(s not in language for s in (
                '@c_outputs(-1,4) @c_result("integer_min",0) func apply(c_uint command, array<bytes> names, int count=-1) as (c_int,uint64)',
                '@c_output_view(4,"bytes") func at(c_size index) as (c_int,c_uint,bytes?)',
                '@factory(1,0,_releaseSubscriptionSnapshot) func snapshot()',
                '@factory(1,0,_releaseSubscriptionSnapshot) func retain()',
                '@factory(0,0,_destroySubscriptionReplay) func allocate()',
                '@c_ref(2) @c_output(4,1) func start(Subscriptions store, Client client, SubscriptionReplayConfig config)',
                '@c_output(2,1) func pending(SubscriberRequest request) as c_int',
                '@factory(1,0,_releaseReply) func errorReply() as Reply?'))):
        raise ValueError("review subscription declarations")
    if any(s not in header for s in (
            "*revision = 0;", "return xredisSubscriptionsApply(store, command, names, count, revision)",
            "*found = xredisSubscriptionSnapshotAt(snapshot, index, &view)",
            "*family = *found ? (unsigned)view.Family : 0", "*name = *found ? view.Name : (xbytesview){0}")):
        raise ValueError("review subscription intent and borrowed view")
    if any(s not in unit for s in (
            "if (replay->Native)", "xredisSubscriptionReplayCreate(store, client->Native, config, &replay->Native)",
            "if (!replay->Native || request->Future)", "xfuture* future = xredisSubscriptionReplayPending(replay->Native)",
            "if (future) {", "request->Future = future;", "xl6RedisReplyRetain(result.ErrorReply, output)",
            "&& raiseCause(result.Cause)", "xredisSubscriptionReplayDestroy(replay->Native)")):
        raise ValueError("review replay ownership and diagnostic lifetime")


def session_contract(session, pool, unit):
    if ('#include "session.inc"' not in (PACKAGE / "native/client.c").read_text(encoding="utf8")
            or '#include "xlang_xredis_session.h"' not in (PACKAGE / "include/xlang_xredis_client.h").read_text(encoding="utf8")
            or '#define XREDIS_MODULE_XREDIS_SUBSCRIPTION_SESSION' not in (PACKAGE / "include/xlang_xredis.h").read_text(encoding="utf8")):
        raise ValueError("review Redis subscription session dependencies")
    # Both factories start the same private managed client. Only a pool assigns a slot.
    def factory(surface, group):
        attempt, = re.findall(rf'class {group} [^\n]+@lifetime\("callback"\)\n(.*?)^end$', surface, re.M | re.S)
        return attempt.splitlines()

    if (factory(session, "SubscriptionConnectAttempt") != [
            line for line in factory(pool, "PoolConnectAttempt") if 'extern "Slot"' not in line]):
        raise ValueError("review Redis session factory routes")
    line, = re.findall(r'^    static extern "xl6RedisSubscriptionSessionCreate" (.+)$', session, re.M)
    if ('@c_ref(3) @c_pack(5,"XL6RedisSessionHandlers",5,3) @c_pack_callback_group(5,"Data",6)' not in line
            or 'SubscriptionSessionSlot slot, SubscriptionSessionConnect factory, '
               'SubscriptionSessionNotify? notify=null, SubscriptionSessionDrop? drop=null) as c_int' not in line
            or any(f'@c_pack_field(5,"{name}",{i},"owned_callback")' not in line
                   or f'@c_owned_callback({i},-1,"XL6RedisPoolOwner",0)' not in line
                   for i, name in enumerate(("Connect", "Notify", "Drop"), 5))):
        raise ValueError("review Redis session callback group")
    if (unit.count("xl6CallbackFailureRecordV1(result)") != 3 or unit.count("releaseSessionStorage(session);") != 2
            or any(item not in unit for item in (
                "session->Handlers.Connect(&current, session->Handlers.Data)", "if (!current.Client) return false;",
                "*output = current.Client;", "XL6RedisSessionEvent event = {session, info};",
                "session->Handlers.Notify(&event, session->Handlers.Data)", "*output = *event->Info;",
                "xl6RedisSubscriptionSessionRetain(event->Session, output)",
                "session->Handlers.Drop(session->Handlers.Data)", "owner->Hold(owner->reference.Data)",
                "if (held) (void)owner->Drop(owner->reference.Data)", "xrtValueRelease(session->EngineHandle)",
                "session->Owner.Drop(session->Owner.reference.Data)", "xrtAtomic32Init(&session->References, 2)",
                "xrtAtomic32FetchSub(&session->Views, 1, XMEMORY_ACQ_REL) == 1",
                "xrtAtomic32FetchAdd(&session->Views, 1, XMEMORY_RELAXED)", "xredisSubscriptionSessionRelease(session->Native)",
                "xredisSubscriptionSessionApply(session->Native, command, names, count, revision)",
                "xredisSubscriptionSessionCurrent(session->Native, generation)", "if (generation->Client) {",
                "if (generation->Client) xredisClientRelease(generation->Client);"))):
        raise ValueError("review Redis session lifetime and editing")
    current, = re.findall(r'class SubscriptionCurrent [^\n]+@lifetime\("owned"\).*?\n(.*?)^end$', session, re.M | re.S)
    if (re.findall(r' func (\w+)\(', current) != ["allocate", "takePush", "subscriberInfo", "subscriberReadable",
                                                 "subscriberTakeBatch", "closed", "clear", "release"]
            or 'xredisClientClose(' in unit
            or '@c_array_span_field(2,"Data","Size",0,"const uint8_t*","size_t") @c_outputs(-1,4)' not in session
            or '@factory(1,0,_releaseSession) func retain() as SubscriptionSession' not in session
            or '@c_output(2,1) func current(SubscriptionCurrent generation)' not in session):
        raise ValueError("review Redis generation read access")


def tracking_contract(client, binding, unit):
    for name in ("TrackingRequest", "CachingRequest", "TrackingPush"):
        if f'@policy("xl6Redis{name}Policy")' not in binding or f'REDIS_POLICY({name},' not in unit:
            raise ValueError("review Redis tracking ownership")
    for method in ("TrackingCall", "CachingCall"):
        prefix = "caching, " if method == "CachingCall" else ""
        for suffix in ("", "Async"):
            if f"xredisClient{method}{suffix}(client->Native, {prefix}args, count, timeout, &request->Future)" not in unit:
                raise ValueError("review Redis tracked query arguments")
    for token in ("offsetof(xredistrackingresult, Request) == 0", "offsetof(xrediscachingresult, Query) == 0",
                  "xl6RedisReplyRetain(reply, output)", "xredisreply* reply = result->Control.Request.Reply;",
                  "raiseCause(result->Control.Request.Cause)", "if (push->Reply) {",
                  "if (push->Reply) xredisReplyRelease(push->Reply)", "*output = push->Reply;",
                  "push->Reply = NULL;", "if (!*found && xrtGetError())", "*status == XREDIS_TRACKING_EVENT",
                  "xredisClientTrackingConfigureAsync(client->Native, &native, timeout, &request->Future)"):
        if token not in unit:
            raise ValueError(f"review Redis tracking lifetime: {token}")
    if (unit.count("if (!prepareRequest(request))") != 5
            or unit.count("if (status == XREDIS_ADMISSION_ERROR) request->AdmissionError = xrtTakeError()") != 5
            or binding.count('@factory(1,0,_releaseReply)') != 4
            or '@c_output(2,1) func trackingTake(TrackingPush push)' not in client
            or '@c_ref(0) @c_array_group(2,1,1,"size_t",2)' not in client
            or 'func trackingConfigureAsync(TrackingConfig config, array<bytes> prefixes, int count, int64 timeout, '
               'TrackingRequest result)' not in client):
        raise ValueError("review Redis tracking admission and reply ownership")


def role_contract(binding, unit):
    for token in ('@policy("xl6RedisRolePolicy")', '@c_null(2,"const xredisrolelimits*") @c_output(3,1)',
                  '@c_ref(1) @c_output(3,1) func read(Reply reply, RoleLimits limits)',
                  '@c_output_view(2,"bytes") @c_output_view(3,"bytes") func info()',
                  '@c_output_view(3,"bytes") func replicaNext()', '@c_output_view(2,"bytes") func masterNext()'):
        if token not in binding:
            raise ValueError(f"review Redis role projection: {token}")
    if (not re.search(r'if \(\*status == XREDIS_ROLE_VALUE\) \{\s+if \(!xredisReplyRetain\(reply\)\) return 0;'
                      r'\s+xl6RedisRoleClear\(role\);\s+role->Source = reply;\s+role->Value = value;', unit)
            or "if (role->Source) xredisReplyRelease(role->Source)" not in unit
            or "xredisRoleReplicaNext(&role->Value.Replicas, &replica)" not in unit
            or "xredisRoleMasterNext(&role->Value.Monitored, name)" not in unit
            or "if (!found && xrtGetError())" not in unit):
        raise ValueError("review Redis role source and cursor ownership")


def sentinel_contract(sentinel, discovery, maintenance, pool, pool_unit):
    if ('#include "sentinel_pool.inc"' not in (PACKAGE / "native/client.c").read_text(encoding="utf8")
            or '#define XREDIS_MODULE_XREDIS_SENTINEL_EVENTS' not in (PACKAGE / "include/xlang_xredis.h").read_text(encoding="utf8")):
        raise ValueError("review Redis Sentinel dependencies")
    routes = re.findall(r'^    extern "xl6RedisAttempt.+$', pool, re.M)
    for phase in ("Seed", "Master"):
        attempt, = re.findall(rf'class Sentinel{phase}Attempt [^\n]+@lifetime\("callback"\)\n(.*?)^end$',
                              sentinel, re.M | re.S)
        if (len(routes) != 9 or routes != re.findall(r'^    extern "xl6RedisAttempt.+$', attempt, re.M)
                or 'extern "Timeout" @c_field get timeout() as int64' not in attempt
                or f'export typedef Sentinel{phase}Connect = func(Sentinel{phase}Attempt) as c_uint' not in sentinel
                or (phase == "Seed") != ('extern "Slot" @c_field get seed() as c_size' in attempt)
                or (phase == "Master") != ('extern "xl6RedisSentinelEndpoint"' in attempt)):
            raise ValueError(f"review Redis Sentinel {phase} callback")
    for group, source, index, fields in (("Discovery", sentinel, 3, ("Seed", "Master")),
                                         ("Pool", pool, 7, ("Seed", "Master", "Notify", "Drop"))):
        line, = re.findall(rf'^    static extern "xl6RedisSentinel{group}Create" (.+)$', source, re.M)
        pack = "XL6RedisDiscoveryHandlers" if index == 3 else "XL6RedisSentinelPoolHandlers"
        if (f'@c_pack({index},"{pack}",{index},{len(fields)}) @c_pack_callback_group({index},"Data",{index + 1})' not in line
                or 'SentinelSeedConnect seed, SentinelMasterConnect master' not in line
                or any(f'@c_pack_field({index},"{name}",{i},"owned_callback")' not in line
                       or f'@c_owned_callback({i},-1,"XL6RedisPoolOwner",0)' not in line
                       for i, name in enumerate(fields, index))):
            raise ValueError(f"review Redis Sentinel {group} callback group")
    for token in ('@factory(5,0,_destroyDiscovery) func open(NetEngine engine, SentinelConfig config, bytes service,',
                  '@factory(1,0,_destroyDiscoveryPending) func pending() as SentinelPending?',
                  '@factory(1,0,_releaseClient) func takeClient() as Client',
                  'extern "xl6RedisSentinelDiscoveryNextWake" @no_raise @c_output(1,1) func nextWake() as c_double',
                  'extern "xrtFutureDestroy" @header("xlang_xredis_client.h") @no_raise @nonblocking '
                  '@c_result("local_drop") func _destroyDiscoveryPending(SentinelPending pending)',
                  'extern "xl6RedisSentinelPoolEventSnapshot" @no_raise @c_output(1,1) func info() as SentinelPoolInfo',
                  '@factory(1,0,_dropPool) func retain() as Pool', 'export typedef SentinelPoolNotify = func(SentinelPoolEvent)'):
        if token not in sentinel:
            raise ValueError(f"review Redis Sentinel callback or view: {token}")
    if (discovery.count("discoveryIdle(discovery)") != 6 or ".RequestClose = discoveryIdle" not in discovery
            or "visit(discovery->Factories.Owner.reference, user)" not in discovery
            or "discovery->Active = true;" not in discovery or "discovery->Active = false;" not in discovery
            or discovery.count("xl6CallbackFailureRecordV1(result)") != 1
            or maintenance.count("xl6CallbackFailureRecordV1(result)") != 2
            or any(token not in discovery for token in (
                "owner->Hold(owner->reference.Data)", "group->Owner.Drop(group->Owner.reference.Data)",
                "if (!attempt->Client) return XREDIS_SENTINEL_FACTORY;", "if (status == XREDIS_SENTINEL_OK)",
                "xredisClientClose(attempt->Client);", "xredisClientRelease(attempt->Client);",
                "*output = attempt->Client;", "status = connect(attempt, group->Handlers.Data);",
                "XL6RedisPoolConnectAttempt attempt = {seed, 0, timeout, engine, group->EngineHandle, NULL};",
                "RedisMasterAttempt attempt = {{0, 0, timeout, engine, group->EngineHandle, NULL}, endpoint};",
                "discoveryConnect(group, group->Handlers.Seed, &attempt, output)",
                "discoveryConnect(group, group->Handlers.Master, &attempt.Start, output)",
                "if (!allocateClient(output)) return -1;\n    if (xredisSentinelDiscoveryTakeClient(",
                "xredisSentinelDiscoveryDestroy(discovery->Native);\n    dropDiscoveryFactories(",
                'REDIS_POLICY(DiscoveryPending, "xredis.sentinel.pending", releaseObserver,'))
            or any(token not in maintenance for token in (
                "if (status != XREDIS_ADMISSION_ACCEPTED && group)", "group->Pool = input.Owner;",
                "xrtAtomic32FetchAdd(&input.Owner->Storage, 1, XMEMORY_RELAXED)",
                "if (group->Pool) releasePoolStorage(group->Pool);", "xl6RedisPoolRetain(event->Pool, output)",
                "XL6RedisDiscoveryHandlers pair = {handlers->Seed, handlers->Master, handlers->Data};",
                "XL6RedisSentinelPoolEvent event = {group->Pool, info};", "*output = *event->Info;",
                "group->Notify(&event, group->Factories.Handlers.Data)", "group->Drop(group->Factories.Handlers.Data)",
                "return publishPool(&input, NULL, 0, slot, status);"))
            or maintenance.count("dropDiscoveryFactories(&group->Factories)") != 2
            or any(token not in pool_unit for token in (
                "xrtAtomic32Init(&input->Owner->Storage, 1);", "xrtAtomic32FetchAdd(&pool->Owners, 1, XMEMORY_RELAXED) == 0",
                "xrtAtomic32FetchAdd(&pool->Storage, 1, XMEMORY_RELAXED);", "releasePoolStorage(pool);",
                "xrtAtomic32FetchSub(&pool->Storage, 1, XMEMORY_ACQ_REL) == 1"))):
        raise ValueError("review Redis Sentinel lifetime and handoff")


def cluster_contract(topology, unit, route, routing):
    if (unit.count("if (change && !xredisClusterTopologyRetain(topology))") != 2
            or unit.count("bool change = storage->Owner != topology;") != 2
            or any(token not in unit for token in (
                "xredisClusterTopologyCreate(reply, format, limits, &slot->Pending)", "slot->Pending = NULL;",
                "*status == XREDIS_CLUSTER_ERROR || *status == XREDIS_CLUSTER_MEMORY",
                "slot->Cause = xrtTakeError()", "if (slot->Pending) xredisClusterTopologyRelease(slot->Pending)",
                "if (!xredisClusterTopologyRetain(topology)) return -1;",
                "if (storage->Owner) xredisClusterTopologyRelease(storage->Owner);",
                "if (change) finishClusterNode(storage, topology, status == XREDIS_CLUSTER_VALUE);",
                "if (change) finishClusterNode(storage, topology, found);",
                'REDIS_POLICY(ClusterTopology, "xredis.cluster.topology", releaseClusterTopology, XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF)'))
            or any(token not in topology for token in (
                '@c_bytes_view(0) @c_output(1,1) func keySlot(bytes key) as c_ushort',
                '@c_const(0) @c_outputs(2,3,4) @c_status(1) @c_output_view(4,"bytes") func redirectRead(',
                '@factory(1,0,_releaseTopology) func take() as ClusterTopology',
                '@c_ref(2) @c_output(4,1) func open(Reply reply, c_uint format, ClusterLimits limits,',
                '@c_result("integer_min",0) func lookup(c_ushort slot, ClusterNode node) as c_int'))):
        raise ValueError("review Redis Cluster topology and node ownership")
    if (routing.count("clusterRouteIdle(route)") != 6
            or any(token not in routing for token in (
                "owner->Hold(owner->reference.Data)", "route->Owner.Drop(route->Owner.reference.Data)",
                "if (!xredisPoolRetain(pool->Native)) return false;", "offer->Selected = pool->Native;",
                "if (!offer.Selected) return XREDIS_CLUSTER_POOL_ERROR;", "xredisPoolRelease(offer.Selected);",
                "xl6CallbackFailureRecordV1(result)", "route->Provider(&offer, route->Data)",
                "xredisClusterRouteCreate(topology, origin, slot, args, count, &options, &route->Native)",
                "route->Active = true;", "route->Active = false;", ".RequestClose = clusterRouteIdle",
                "visit(route->Owner.reference, user)", "return clusterNative(future, result.UsedAsking, output);",
                "if (xl6RedisClusterNativeAsking(request)) return xl6RedisAskingPoll(request, output);",
                "return xl6RedisRequestPoll(request, &output->Query);",
                "xl6RedisClusterNativeAsking(request) ? xl6RedisAskingControlReply(request, output) : 0",
                "!xl6RedisClusterNativeAsking(request) || xl6RedisAskingRaiseControlCause(request)"))
            or any(token not in route for token in (
                'export typedef ClusterPoolProc = func(ClusterPoolOffer) as c_uint',
                '@c_ref(5) @c_owned_callback(6,-1,"XL6RedisPoolOwner",2) @c_result("owned_view") @factory(9,0,_destroyRoute)',
                'func selectPool(SharedPool pool)', '@factory(1,0,_dropClusterPending) func pending() as ClusterPending?',
                '@factory(1,0,_dropClusterNative) func resultFuture() as ClusterNative?',
                '@c_output_view(2,"bytes") @c_output_view(3,"bytes") func result() as (ClusterRouteResult,bytes?,bytes?)'))):
        raise ValueError("review Redis Cluster provider, native outcomes and route lifetime")

def nodes_contract(nodes, unit, pool, route, routing):
    if (unit.count("xl6CallbackFailureRecordV1(result)") != 3
            or any(token not in unit for token in (
                "xrtValueRetain(handle)", "owner->Hold(owner->reference.Data)", "cache->Owner.Drop(cache->Owner.reference.Data)",
                "xrtAtomic32Init(&cache->References, 2)", "xrtAtomic32FetchSub(&cache->Views, 1, XMEMORY_ACQ_REL) == 1",
                "xrtAtomic32FetchSub(&cache->References, 1, XMEMORY_ACQ_REL) == 1",
                "p->Thread == frame.Thread", "cache->Handlers.Authorize(&view, cache->Handlers.Data)",
                "cache->Handlers.Connect(&view, &current, cache->Handlers.Data)", "if (!current.Client) return false;",
                "cache->Handlers.Drop(cache->Handlers.Data)", "xrtValueRelease(cache->EngineHandle)",
                "xredisClusterNodesGetPool(&key, remaining, cache->Native, &slot->Selected)",
                "host, address->Port, address->Slot, address->Tls, address->Reason"))
            or any(token not in pool for token in (
                "if (slot->Selected) xredisPoolRelease(slot->Selected);", "(*output)->NodeOwned = true;",
                "input->Owner->NodeOwned = false;", "if (!pool->NodeOwned) xredisPoolClose(native);",
                ".RequestClose = sharedPoolSlotIdle"))
            or any(token not in routing for token in (
                "xl6RedisClusterNodesRetain(cache, &route->Cache)", "xl6RedisClusterNodesRelease(route->Cache)",
                "xredisClusterNodesGetPool, cache->Native, output", "clusterProvider, route, output"))
            or '@factory(7,0,_destroyRoute)' not in route or 'ClusterRouteConfig config, ClusterNodes cache)' not in route
            or any(token not in nodes for token in (
                'class ClusterEndpoint @header("xlang_xredis_client.h") @lifetime("callback")',
                'func(ClusterEndpoint) as bool', 'func(ClusterEndpoint, PoolConnectAttempt)',
                '@c_pack_callback_group(3,"Data",4)', '@c_pack_field(3,"Authorize",3,"owned_callback")',
                '@c_pack_field(3,"Connect",4,"owned_callback")', '@c_pack_field(3,"Drop",5,"owned_callback")',
                'func getPool(ClusterAddress address, bytes host, int64 remaining, SharedPoolSlot output) as c_uint'))):
        raise ValueError("review Redis Cluster node policy, transfer and retirement")


def refresh_contract(binding, unit):
    if (unit.count('xl6RedisClusterNodesRelease(refresh->Nodes);') != 2
            or any(token not in binding for token in (
            '@c_array_group(1,1,3,"size_t",4) @c_array_record(1,"xredisclusteraddress")',
            '@c_array_span_field(1,"Host.Data","Host.Size",0,"const uint8_t*","size_t")',
            '@c_array_field(1,"Port",1,"value") @c_array_field(1,"Tls",2,"value")',
            '@c_ref(5) @c_result("owned_view") @factory(4,0,_releaseRefresh)',
            'func start(bool force, ClusterRefreshRequest output) as c_int',
            'func snapshot(ClusterMapSlot slot) as c_int', 'func snapshot() as ClusterMap?',
            'func resultFuture() as ClusterNative?', 'func poll() as (c_int,ClusterRefreshResult)',
            'func origin() as (ClusterAddress,bytes?)', 'func info() as (ClusterMapInfo,bytes?)'))
            or any(token not in unit for token in (
                'xl6RedisClusterNodesRetain(nodes, &refresh->Nodes)',
                'xredisClusterRefreshCreate(nodes->Native, seeds, count, config, &refresh->Native)',
                'xrtAtomic32FetchSub(&refresh->Views, 1, XMEMORY_ACQ_REL) == 1',
                'xredisClusterRefreshClose(native);', 'xl6RedisClusterNodesRelease(refresh->Nodes);',
                'if (!prepareRequest(output)) return XREDIS_ADMISSION_ERROR;',
                'xredisClusterRefreshStart(refresh->Native, force, &output->Future)',
                'output->AdmissionError = xrtTakeError()', 'xredisClusterRefreshDiscover(refresh->Native, map)',
                'if (!clusterMapSlotAvailable(slot)) return XREDIS_CLUSTER_ERROR;',
                'xredisClusterRefreshSnapshot(refresh->Native, &slot->Pending, &slot->Stale)',
                'xredisClusterMapRelease(slot->Pending)', 'xl6RedisClusterTopologyRetain(native.Topology, output)',
                '*host = native.Origin.Host;', '*host = r->Origin.Host;', '*address = clusterAddress(&r->Origin);',
                'xl6RedisClusterMapRetain(r->Map, output)', 'clusterNative(xrtFutureRef(r->Native), false, output)',
                'xl6RedisReplyRetain(r->Query.Reply, output)', 'raiseCause(r->Query.Cause)'))):
        raise ValueError("review Redis Cluster refresh seeds, retained outcomes and snapshots")


def managed_contract(binding, unit):
    arguments = ('@c_array_group(2,1,1,"size_t",2) @c_array_record(2,"xbytesview") '
                 '@c_array_span_field(2,"Data","Size",0,"const uint8_t*","size_t")')
    if (binding.count(arguments) != 2 or unit.count("if (!prepareRequest(request)) return XREDIS_ADMISSION_ERROR;") != 2
            or unit.count("request->AdmissionError = xrtTakeError();") != 2
            or unit.count("xl6RedisClusterNodesRelease(client->Nodes);") != 2
            or any(token not in binding for token in (
                '@c_array_group(3,3,3,"size_t",6) @c_array_record(3,"xredisclusteraddress")',
                '@c_array_span_field(3,"Host.Data","Host.Size",0,"const uint8_t*","size_t")',
                '@c_array_field(3,"Port",1,"value") @c_array_field(3,"Tls",2,"value")',
                '@c_ref(7) @c_result("owned_view") @factory(6,0,_releaseClusterClient)',
                'func poll() as (c_int,ClusterClientReady)', 'func poll() as (c_int,ClusterClientResult)',
                'func invalidate() as bool', 'func hosts() as (bytes?,bytes?)',
                'func resultFuture() as ClusterNative?', 'func snapshot(ClusterMapSlot slot) as c_int'))
            or any(token not in unit for token in (
                'xl6RedisClusterNodesRetain(nodes, &client->Nodes)', 'client->EngineHandle = xrtValueRetain(handle)',
                'xredisClusterClientCreate(scope.engine, affinity, nodes->Native, seeds, count, &options,',
                'xrtAtomic32FetchSub(&client->Views, 1, XMEMORY_ACQ_REL) == 1', 'xredisClusterClientClose(native);',
                'xredisClusterClientSnapshot(client->Native, &slot->Pending, &slot->Stale)',
                'xredisClusterClientCall(client->Native, slot, args, count, timeout, &request->Future)',
                'xredisClusterClientCallSync(client->Native, slot, args, count, timeout, &result)',
                'if (status == XREDIS_ADMISSION_ACCEPTED) {', 'operation->Synchronous = true;',
                'if (!request->Future || !operation->Synchronous)', 'sizeof(RedisClusterOperation)',
                '*host = r->Route.Address.Host;', '*attemptHost = r->Route.AttemptAddress.Host;',
                'clusterNative(xrtFutureRef(r->Native), r->Route.UsedAsking, output)',
                'xl6RedisReplyRetain(r->Route.Query.Reply, output)', 'xl6RedisReplyRetain(r->Route.Control.Reply, output)',
                'raiseCause(r->Route.Query.Cause)', 'raiseCause(r->Route.Control.Cause)'))):
        raise ValueError("review Cluster client engine, wait, snapshot and result ownership")


def language_mapping(table, manifest):
    artifact = manifest["artifact"]
    if set(artifact.get("runtimeSymbols", ())) != {
            "xl6ExecutionResourceEnterV1", "xl6ExecutionResourceLeaveV1", "xl6NativeHandleAccessBeginV1",
            "xl6NativeHandleAccessEndV1", "xl6NetAddressHandlePolicyV1Get", "xl6NetEngineHandlePolicyV1Get",
            "xl6NetAddressListHandlePolicyV1Get", "xl6NetResolverHandlePolicyV1Get",
            "xl6ExecutionResourceRetainV1", "xl6ExecutionResourceReleaseV1",
            "xl6ForeignNetClientVisitV1", "xl6TlsIdentityHandlePolicyV1Get",
            "xl6ErrorScopeBegin", "xl6ErrorScopeEnd", "xl6CallbackFailureRecordV1"}:
        raise ValueError("review Redis client runtime symbols")
    if set(artifact["xrtModules"]) != {"XRT_MODULE_CORE", "XRT_MODULE_ATOMIC", "XRT_MODULE_NUMBER_FLOAT",
                                       "XRT_MODULE_NUMBER_INTEGER", "XRT_MODULE_NET_TCP_DIAL", "XRT_MODULE_FUTURE",
                                       "XRT_MODULE_VALUE_CONTAINER", "XRT_MODULE_HASH64",
                                       "XRT_MODULE_BUFFER", "XRT_MODULE_UNICODE"} | TLS_MODULES:
        raise ValueError("review Redis module requirements")
    if set(artifact["cSources"]) != {"native/xredis.c", "native/compat.c", "native/reply.c", "native/reader.c", "native/client.c"}:
        raise ValueError("review Redis sources")
    if "src/compat.xl" not in artifact["xlSources"]:
        raise ValueError("missing Redis migration API")
    if "src/pool.xl" not in artifact["xlSources"]:
        raise ValueError("missing Redis pool definitions")
    if "src/pubsub.xl" not in artifact["xlSources"]:
        raise ValueError("missing Redis Pub/Sub definitions")
    pubsub_adapter = (PACKAGE / "include/xlang_xredis_pubsub.h").read_text(encoding="utf8")
    pubsub_contract((PACKAGE / "src/pubsub.xl").read_text(encoding="utf8"), pubsub_adapter)
    if "src/subscriber.xl" not in artifact["xlSources"]:
        raise ValueError("missing Redis subscriber definitions")
    for name in ("tracking", "role", "sentinel", "cluster_topology", "cluster_route", "cluster_nodes",
                 "cluster_refresh", "cluster_client"):
        if (f"src/{name}.xl" not in artifact["xlSources"]
                or f'#include "{name}.inc"' not in (PACKAGE / "native/client.c").read_text(encoding="utf8")
                or f'#include "xlang_xredis_{name}.h"' not in (PACKAGE / "include/xlang_xredis_client.h").read_text(encoding="utf8")):
            raise ValueError(f"missing Redis {name} sources")
    if "src/session.xl" not in artifact["xlSources"]:
        raise ValueError("missing Redis subscription session definitions")
    if "src/subscriptions.xl" not in artifact["xlSources"]:
        raise ValueError("missing Redis subscription recovery definitions")
    language = "\n".join((PACKAGE / name).read_text(encoding="utf8") for name in artifact["xlSources"]
                         if name not in ("src/pool.xl", "src/subscriber.xl", "src/subscriptions.xl",
                                         "src/session.xl", "src/tracking.xl", "src/role.xl", "src/sentinel.xl",
                                         "src/cluster_topology.xl", "src/cluster_route.xl", "src/cluster_nodes.xl",
                                         "src/cluster_refresh.xl", "src/cluster_client.xl"))
    adapter = "\n".join(p.read_text(encoding="utf8") for p in [
        *sorted((PACKAGE / "include").glob("*.h")),
        *(PACKAGE / name for name in artifact["cSources"] if name != "native/xredis.c")])
    client_contract(language, adapter)
    pool = (PACKAGE / "src/pool.xl").read_text(encoding="utf8")
    pool_unit = (PACKAGE / "native/pool.inc").read_text(encoding="utf8")
    pool_contract(pool, adapter, pool_unit)
    language += "\n" + pool
    connector_contract(table, language, pool_unit)
    adapter += "\n" + pool_unit
    subscriber = (PACKAGE / "src/subscriber.xl").read_text(encoding="utf8")
    subscriber_unit = (PACKAGE / "native/subscriber.inc").read_text(encoding="utf8")
    subscriber_contract(language, subscriber, subscriber_unit)
    language += "\n" + subscriber
    adapter += "\n" + subscriber_unit
    subscriptions = (PACKAGE / "src/subscriptions.xl").read_text(encoding="utf8")
    recovery_unit = (PACKAGE / "native/subscriptions.inc").read_text(encoding="utf8")
    recovery_header = (PACKAGE / "include/xlang_xredis_subscriptions.h").read_text(encoding="utf8")
    subscriptions_contract(subscriptions, recovery_header, recovery_unit)
    language += "\n" + subscriptions
    adapter += "\n" + recovery_unit
    session = (PACKAGE / "src/session.xl").read_text(encoding="utf8")
    session_unit = (PACKAGE / "native/session.inc").read_text(encoding="utf8")
    session_contract(session, pool, session_unit)
    language += "\n" + session
    adapter += "\n" + session_unit
    tracking = (PACKAGE / "src/tracking.xl").read_text(encoding="utf8")
    tracking_unit = (PACKAGE / "native/tracking.inc").read_text(encoding="utf8")
    tracking_contract(language, tracking, tracking_unit)
    role = (PACKAGE / "src/role.xl").read_text(encoding="utf8")
    role_unit = (PACKAGE / "native/role.inc").read_text(encoding="utf8")
    role_contract(role, role_unit)
    language += "\n" + tracking + "\n" + role
    adapter += "\n" + tracking_unit + "\n" + role_unit
    sentinel = (PACKAGE / "src/sentinel.xl").read_text(encoding="utf8")
    discovery = (PACKAGE / "native/sentinel.inc").read_text(encoding="utf8")
    maintenance = (PACKAGE / "native/sentinel_pool.inc").read_text(encoding="utf8")
    sentinel_contract(sentinel, discovery, maintenance, pool, pool_unit)
    language += "\n" + sentinel
    adapter += "\n" + discovery + "\n" + maintenance
    topology = (PACKAGE / "src/cluster_topology.xl").read_text(encoding="utf8")
    topology_unit = (PACKAGE / "native/cluster_topology.inc").read_text(encoding="utf8")
    route = (PACKAGE / "src/cluster_route.xl").read_text(encoding="utf8")
    route_unit = (PACKAGE / "native/cluster_route.inc").read_text(encoding="utf8")
    cluster_contract(topology, topology_unit, route, route_unit)
    nodes = (PACKAGE / "src/cluster_nodes.xl").read_text(encoding="utf8")
    nodes_unit = (PACKAGE / "native/cluster_nodes.inc").read_text(encoding="utf8")
    nodes_contract(nodes, nodes_unit, pool_unit, route, route_unit)
    refresh = (PACKAGE / "src/cluster_refresh.xl").read_text(encoding="utf8")
    refresh_unit = (PACKAGE / "native/cluster_refresh.inc").read_text(encoding="utf8")
    refresh_contract(refresh, refresh_unit)
    managed = (PACKAGE / "src/cluster_client.xl").read_text(encoding="utf8")
    managed_unit = (PACKAGE / "native/cluster_client.inc").read_text(encoding="utf8")
    managed_contract(managed, managed_unit)
    language += "\n" + managed
    adapter += "\n" + managed_unit
    language += "\n" + refresh
    adapter += "\n" + refresh_unit
    language += "\n" + topology + "\n" + route + "\n" + nodes
    adapter += "\n" + topology_unit + "\n" + route_unit + "\n" + nodes_unit
    entries = re.findall(r"^export const (?:c_int|c_uint|uint64|c_size) (XREDIS_\w+) = (-?\d+)$", language, re.M)
    constants = dict(entries)
    expected = selected(table["enumerators"]).keys() | selected(table["macros"]).keys()
    if len(entries) != len(constants) or constants.keys() != expected:
        raise ValueError(f"review Redis constant mappings: {sorted(constants.keys() ^ expected)}")
    groups = {"Command": ("size", "write"),
              "Cluster": ("keySlot", "limitsInit", "redirectRead"),
              "ClusterTopology": ("open", "retain", "release", "info", "lookup", "node", "range"),
              "ClusterRoute": ("configInit", "open", "step", "pending", "nextWake", "result", "resultFuture", "cancel", "close"),
              "ClusterClient": ("configInit", "open", "retain", "release", "call", "callSync", "ready", "closed",
                                "invalidate", "snapshot", "info", "close"),
              "ClusterMap": ("retain", "release", "info"),
              "ClusterRefresh": ("configInit", "open", "retain", "release", "start", "invalidate", "discover",
                                 "step", "pending", "nextWake", "snapshot", "info", "close", "closed"),
              "ClusterNodes": ("configInit", "open", "retain", "release", "getPool", "retire", "info", "close", "closed"),
              "SentinelDiscovery": ("configInit", "open", "step", "pending", "nextWake", "result", "takeClient",
                                    "cancel", "close"),
              "Tracking": ("configInit", "eventRead"),
              "Role": ("limitsInit", "read", "replicaNext", "masterNext"),
              "PubSub": ("commandSize", "commandWrite", "eventRead", "pongRead"),
              "SubscriptionSession": ("configInit", "open", "retain", "release", "apply", "info", "current", "close", "closed"),
              "Subscriptions": ("configInit", "open", "retain", "release", "apply", "info", "snapshot"),
              "SubscriptionSnapshot": ("retain", "release", "info", "at"),
              "SubscriptionReplay": ("configInit", "start", "step", "pending", "result", "cancel", "close"),
              "Reader": ("configInit", "open", "close", "reset", "info", "feed", "finish"),
              "ReplyReader": ("configInit", "open", "close", "reset", "info", "feed", "finish"),
              "Reply": ("retain", "release", "info", "get", "doubleValue"),
              "Client": ("configInit", "initConfigInit", "connect", "connectInit", "retain", "release",
                         "ready", "closed", "call", "callAsync", "info", "takePush", "close",
                         "dialConfigInit", "dial", "dialAddresses", "transactionConfigInit", "transaction",
                         "transactionAsync", "watch", "watchAsync", "tlsConfigInit", "tlsConnect", "tlsDial",
                         "tlsDialAddresses", "tlsAuthConnectV1", "tlsAuthDialV1", "tlsAuthDialAddressesV1",
                         "subscriberConfigInit", "subscriberStart", "subscriberCommand", "subscriberCommandAsync",
                         "subscriberInfo", "subscriberReadable", "subscriberTakeBatch",
                         "trackingObserve", "trackingInfo", "trackingConfigureAsync", "trackingTake",
                         "trackingCall", "trackingCallAsync", "cachingCall", "cachingCallAsync"),
              "Pool": ("configInit", "open", "retain", "release", "acquireAsync", "acquire", "info", "close", "closed",
                       "connectConfigInit", "connect", "connectInfo", "sentinelConfigInit", "sentinel",
                       "sentinelRefresh", "sentinelSetRefreshInterval", "sentinelInfo", "sentinelEventConfigInit",
                       "sentinelListen", "sentinelEventInfo"),
              "SharedPool": ("open", "call", "callAsync", "askingCall", "askingCallAsync", "connect"),
              "Lease": ("retain", "release", "call", "callAsync", "returnToPool", "abort", "closed", "watch",
                        "watchAsync", "transaction", "transactionAsync", "askingCall", "askingCallAsync"),
              "Watch": ("configInit", "retain", "release", "closed", "abort", "call", "callAsync",
                        "commit", "commitAsync")}
    if CONTRACTS.keys() & EXAMPLES.keys():
        raise ValueError("Redis tests and examples need distinct run names")
    mapping = {}
    for group, methods in groups.items():
        block, = re.findall(rf'^export (?:extern "[^"]+" )?class {group}\b[^\n]*\n(.*?)^end$', language, re.M | re.S)
        for method in methods:
            suffix = {"open": "Create", "close": "Close" if group in ("Client", "Pool", "SubscriptionSession", "ClusterNodes", "ClusterRefresh",
                                                             "ClusterClient") else "Destroy",
                      "start": "Start" if group == "ClusterRefresh" else "Create", "returnToPool": "Return", "doubleValue": "Double"}.get(
                method, method[0].upper() + method[1:])
            # Subscriber methods operate on the original Client throughout its lifetime.
            prefix = "" if group == "Client" and method.startswith("subscriber") else group
            if group == "SentinelDiscovery" and method == "configInit":
                prefix = "Sentinel"
            if group == "Pool" and method.startswith("sentinel"):
                prefix = "Sentinel" if method == "sentinelEventConfigInit" else "SentinelPool"
                suffix = suffix.removeprefix("Sentinel") or "Create"
            native = "xredis" + prefix + suffix
            if native in ("xredisWatchAbort", "xredisLeaseReturn", "xredisLeaseAbort"):
                if block.count(f'extern "{native}" @no_raise @c_result("bool_status") func {method}()') != 1:
                    raise ValueError(f"review direct {native}")
                mapping[native] = group + "." + method
                continue
            drop = suffix in ("Destroy", "Release")
            target = "xl6ForeignViewCloseV1" if drop else "xl6Redis" + prefix + suffix
            matches = re.findall(rf'^    (?:static )?extern "{target}" .* func {method}\(.*$', block, re.M)
            count = {"open": 2, "connect": 2, "connectInit": 2, "dial": 4, "dialAddresses": 4,
                     "start": 2, "subscriberStart": 2}.get(method, 1)
            if method in ("open", "connect") and group in (
                    "Pool", "SharedPool", "SubscriptionSession", "SentinelDiscovery", "ClusterRoute", "ClusterNodes", "ClusterRefresh",
                                                             "ClusterClient"):
                count = 1
            if group == "ClusterRefresh" and method == "start":
                count = 1
            if group == "Role" and method == "read":
                count = 2
            visitor = method.startswith("tls") and method != "tlsConfigInit"
            if visitor:
                count = 2
            if len(matches) != count:
                raise ValueError(f"missing or ambiguous method: {group}.{method}")
            if method == "connectInit" and (len(re.findall(
                    r'^    static extern "xl6RedisClientConnectInitDefault" .* func connectInit\(', block, re.M)) != 2
                    or "xl6RedisClientConnectInit(engine, remote, affinity, config, NULL," not in adapter):
                raise ValueError("missing default Redis setup")
            if drop:
                if not all('@c_control(0)' in line for line in matches) or not re.search(rf'\b{native}\(', adapter):
                    raise ValueError(f"missing release: {native}")
            else:
                impl = "visit" + suffix if visitor else target
                result_type = "void" if (group in ("PubSub", "Tracking") and method.endswith("Read")
                                         or native == "xredisSubscriptionSnapshotAt") else "(?:bool|int)"
                if native == "xredisClusterRouteCreate":
                    impl = "createClusterRoute"
                if native == "xredisClusterRefreshNextWake":
                    result_type = "double"
                if native == "xredisClusterNodesGetPool":
                    result_type = "unsigned int"
                body = re.search(rf'^(?:static (?:inline )?)?{result_type} {impl}\([^{{;]*\)\s*{{(.*?)^\}}',
                                 adapter, re.M | re.S)
                if not body or len(re.findall(rf'\b{native}\(', body[1])) != 1:
                    raise ValueError(f"review calls to {native}")
            mapping[native] = group + "." + method
    if mapping.keys() != selected(table["functions"]).keys():
        raise ValueError("incomplete Redis API mapping")
    callback, = table["callbacks"]["xredisreadproc"]
    if (callback["declaration"] != "typedef xredisreadaction (*xredisreadproc)(const xredisreadevent* Event, ptr User);"
            or language.count('@lifetime("callback")') != 9 or 'export typedef ReadProc = func(ReadEvent) as c_int' not in language
            or language.count(',-1,"XL6RedisReadOwner",2)') != 2 or ".TraceRaw = traceReader" not in adapter
            or ".RequestClose = idle" not in adapter or "owner->Hold(" not in adapter or "reader->Owner.Drop(" not in adapter):
        raise ValueError("review Redis callback ABI and ownership")
    fields = {}
    for name, (record,) in selected(table["records"]).items():
        if record["kind"] == "enum":
            continue
        expected = list(field_names(record["fieldDeclarations"]))
        if name == "xredisclusterwait":
            if ("operation->Wait = result.Wait;" not in managed_unit
                    or "request->Future = result.Future;" not in managed_unit
                    or "*output = operation->Wait;" not in managed_unit
                    or "func waitResult() as c_int" not in managed):
                raise ValueError("review Cluster synchronous wait and future transfer")
            actual = ["Wait", "Future"]
        elif name == "xredisclusternode":
            block = topology.split("class ClusterNode ")[1].split("\nend")[0]
            actual = re.findall(r'extern "xl6RedisClusterNode(\w+)" @no_raise @c_result\("bytes_view"\)', block)
            for label in actual:
                if f"xl6RedisClusterNode{label}(xredisclusternode* node) {{ return node->{label}; }}" not in adapter:
                    raise ValueError("review Redis Cluster node text")
            actual += re.findall(r'extern "(\w+)" @c_field get ', block)
        elif name == "xredissentinelendpoint":
            if ('*port = endpoint->Port;' not in discovery or '*host = endpoint->Host;' not in discovery
                    or '@c_output_view(2,"bytes") func endpoint() as (c_ushort,bytes?)' not in sentinel):
                raise ValueError("review Redis Sentinel endpoint")
            actual = ["Host", "Port"]
        elif name == "xredistrackingpush":
            push = tracking.split("class TrackingPush ")[1].split("\nend")[0]
            actual = ["Reply", *re.findall(r'extern "(\w+)" @c_field get ', push)]
        elif name == "xredissubscriptionsessioncurrent":
            current = session.split("class SubscriptionCurrent ")[1].split("\nend")[0]
            actual = ["Client", *re.findall(r'extern "(\w+)" @c_field get ', current)]
        elif name == "xredissubscriptionview":
            actual = re.findall(r"view\.(\w+)", recovery_header)
        elif name == "xredistransactioncommand":
            if "(xredistransactioncommand){args ? args + offset : NULL, widths[i]}" not in adapter:
                raise ValueError("review Redis command argument spans")
            actual = ["Arguments", "Count"]
        elif name == "xredisreadevent":
            actual = re.findall(r'extern "(\w+)" @c_field get ', language.split("class ReadEvent ")[1].split("\nend")[0])
            if "return event->Data;" not in adapter:
                raise ValueError("read event data is missing")
            actual.append("Data")
        else:
            typename = {"xredisreplyvalue": "XL6RedisReplyValue", "xredisclientinitconfig": "XL6RedisClientInitConfig",
                        "xredispubsubevent": "XL6RedisPubSubEvent",
                        "xredissubscriberresult": "XL6RedisSubscriberResult",
                        "xredistrackingconfig": "XL6RedisTrackingConfig", "xredistrackingresult": "XL6RedisTrackingResult",
                        "xrediscachingresult": "XL6RedisCachingResult", "xredistrackingevent": "XL6RedisTrackingEvent",
                        "xredisrolecursor": "XL6RedisRoleCursor", "xredisroleinfo": "XL6RedisRoleInfo",
                        "xredisclusterredirect": "XL6RedisClusterRedirect",
                        "xredisclusteraddress": "XL6RedisClusterAddress",
                        "xredisclusterrouteconfig": "XL6RedisClusterRouteConfig",
                        "xredisclusterrouteresult": "XL6RedisClusterRouteResult",
                        "xredisclusterclientconfig": "XL6RedisClusterClientConfig",
                        "xredisclusterclientresult": "XL6RedisClusterClientResult",
                        "xredisclustermapinfo": "XL6RedisClusterMapInfo",
                        "xredisclusterrefreshresult": "XL6RedisClusterRefreshResult",
                        "xredisclusternodesconfig": "XL6RedisClusterNodesConfig",
                        "xredissentinelconfig": "XL6RedisSentinelConfig", "xredissentinelresult": "XL6RedisSentinelResult",
                        "xredissentinelpoolconfig": "XL6RedisSentinelPoolConfig",
                        "xredisrolereplica": "XL6RedisRoleReplica",
                        "xredissubscriptionsessionconfig": "XL6RedisSessionConfig",
                        "xredissubscriptionreplayresult": "XL6RedisSubscriptionReplayResult",
                        "xredisleaseresult": "XL6RedisLeaseResult", "xredisaskingresult": "XL6RedisAskingResult",
                        "xredisclienttlsconfig": "XL6RedisClientTlsConfig",
                        "xredispoolconnectconfig": "XL6RedisPoolConnectConfig",
                        "xredistransactionresult": "XL6RedisTransactionResult", "xrediswatchresult": "XL6RedisWatchResult",
                        "xredisreadyresult": "XL6RedisReadyResult", "xredisrequestresult": "XL6RedisRequestResult"}.get(name, name)
            block, = re.findall(rf'^export extern "{typename}" struct [^\n]+\n(.*?)^end$', language, re.M | re.S)
            actual = re.findall(r"^    \w+ (\w+)$", block, re.M)
            if name == "xredisreplyvalue":
                if (re.findall(r"\bnode\.(\w+)", adapter) != [*actual, "Data"]
                        or '@c_output_view(3,"bytes") func get(c_size index) as (ReplyValue,bytes?)' not in language):
                    raise ValueError("review reply metadata and payload")
                actual.insert(5, "Data")
            elif name == "xredispubsubevent":
                # Reply is the caller's handle. The three views become independent optional bytes.
                views = re.findall(r"\*(\w+) = event->(\w+);", pubsub_adapter)
                if (views != [("channel", "Channel"), ("pattern", "Pattern"), ("payload", "Payload")]
                        or re.findall(r"event->(\w+)", pubsub_adapter) != [*actual, *(key for _, key in views)]):
                    raise ValueError("review Pub/Sub event projection")
                actual = ["Reply", *actual[:3], *(key for _, key in views), *actual[3:]]
            elif name == "xredispoolconnectconfig":
                projected, = re.findall(r"\(XL6RedisPoolConnectConfig\)\{(.*?)\};", adapter, re.S)
                native, = re.findall(r"\(xredispoolconnectconfig\)\{(.*?)\};", adapter, re.S)
                if (re.findall(r"native\.(\w+)", projected) != actual or re.findall(r"options->(\w+)", native) != actual
                        or "options->Size, startAttempt, dropFactory, factory," not in native):
                    raise ValueError("review Redis pool connector projection")
                actual[1:1] = ["Connect", "Drop", "Data"]
            elif name == "xredisclienttlsconfig":
                projected, = re.findall(r"\(XL6RedisClientTlsConfig\)\{(.*?)\};", adapter, re.S)
                native, = re.findall(r"\(xredisclienttlsconfig\)\{(.*?)\};", adapter, re.S)
                if (re.findall(r"tls\.(\w+)", projected) != actual or "options->Size, *session," not in native
                        or re.findall(r"options->(\w+)", native) != actual):
                    raise ValueError("review Redis TLS session projection")
                actual.insert(1, "Session")
            elif name == "xredisclientinitconfig":
                setup, = re.findall(r"\*storage = \(xredisclientinitconfig\)\{(.*?)\};", adapter, re.S)
                if (re.findall(r"init->(\w+)", setup) != actual
                        or "init->Flags, username, password," not in setup
                        or "name, init->Database" not in setup
                        or adapter.count("setupView(&setup, init, username, password, name)") != 18
                        or language.count('bytes username=b"", bytes password=b"", bytes name=b""') != 58):
                    raise ValueError("review Redis setup fields")
                actual[3:3] = ["Username", "Password", "Name"]
            elif name == "xredistrackingconfig":
                projected, = re.findall(r"\(XL6RedisTrackingConfig\)\{(.*?)\};", tracking_unit, re.S)
                native, = re.findall(r"xredistrackingconfig native = \{(.*?)\};", tracking_unit, re.S)
                if (re.findall(r"config\.(\w+)", projected) != actual or re.findall(r"config->(\w+)", native) != actual
                        or "count ? prefixes : NULL, count" not in native):
                    raise ValueError("review Redis tracking prefixes")
                actual += ["Prefixes", "PrefixCount"]
            elif name in ("xredistrackingresult", "xrediscachingresult"):
                projected, = re.findall(rf"\({typename}\)\{{((?:requestResult|trackingResult)\(.*?)\}};", tracking_unit, re.S)
                if re.findall(r"result->(\w+)", projected) != actual:
                    raise ValueError("review Redis receive sequence and control results")
            elif name == "xredistrackingevent":
                if re.findall(r"event\.(\w+)", tracking_unit) != actual:
                    raise ValueError("review Redis tracking event")
                actual.insert(0, "Reply")
            elif name == "xredisrolecursor":
                if re.findall(r"cursor->(\w+)", role_unit) != actual:
                    raise ValueError("review Redis role cursor")
                actual.insert(0, "Source")
            elif name == "xredisroleinfo":
                if re.findall(r"value->(\w+)", role_unit) != [*actual, "MasterHost", "LinkText"]:
                    raise ValueError("review Redis role status")
                actual[2:2] = ["MasterHost", "LinkText"]
            elif name == "xredisrolereplica":
                if re.findall(r"replica\.(\w+)", role_unit) != [*actual, "Host"]:
                    raise ValueError("review Redis replica address")
                actual.insert(0, "Host")
            elif name == "xredisclusterredirect":
                if re.findall(r"redirect\.(\w+)", topology_unit) != [*actual, "Host"]:
                    raise ValueError("review Redis Cluster redirect")
                actual.insert(3, "Host")
            elif name == "xredisclusteraddress":
                if (re.findall(r"address->(\w+)", route_unit) != actual or "*host = offer->Address->Host;" not in route_unit
                        or "*host = result->Address.Host;" not in route_unit
                        or "*attemptHost = result->AttemptAddress.Host;" not in route_unit):
                    raise ValueError("review Redis Cluster endpoint addresses")
                actual.insert(0, "Host")
            elif name == "xredisclusterrouteconfig":
                projected, = re.findall(r"\(XL6RedisClusterRouteConfig\)\{(.*?)\};", route_unit, re.S)
                native, = re.findall(r"xredisclusterrouteconfig options = \{(.*?)\};", route_unit, re.S)
                if (re.findall(r"config->(\w+)", projected) != actual or re.findall(r"config->(\w+)", native) != actual
                        or "config->Tls, selectPool, context" not in native):
                    raise ValueError("review Redis Cluster provider")
                actual += ["GetPool", "Data"]
            elif name == "xredisclusterclientconfig":
                projected, = re.findall(r"\(XL6RedisClusterClientConfig\)\{(.*?)\};", managed_unit, re.S)
                options, = re.findall(r"xredisclusterclientconfig options = \{(.*?)\};", managed_unit, re.S)
                route_data, = re.findall(r'xredisclusterrouteconfig options = \{(.*?)\};', route_unit, re.S)
                if (re.findall(r"k\.(\w+)", projected) != actual
                        or re.findall(r"config->(\w+)", options) != actual[:-1]
                        or "route = &config->Route;" not in managed_unit
                        or re.findall(r"route->(\w+)", options) != re.findall(r"config->(\w+)", route_data)
                        or "route->Tls, NULL, NULL" not in options):
                    raise ValueError("review Cluster client configuration and route transport")
            elif name == "xredisclusterclientresult":
                projected, = re.findall(r"\(XL6RedisClusterClientResult\)\{r->(.*?)\};", managed_unit, re.S)
                if actual[-1] != "HasNative":
                    raise ValueError("review Cluster native presence")
                actual[-1] = "Native"
                if re.findall(r"r->(\w+)", "r->" + projected) != actual:
                    raise ValueError("review Cluster client result fields")
            elif name == "xredisclustermapinfo":
                projected, = re.findall(r"\(XL6RedisClusterMapInfo\)\{(.*?)\};", refresh_unit, re.S)
                if re.findall(r"native\.(\w+)", projected) != actual:
                    raise ValueError("review Redis Cluster map fields")
                actual.insert(4, "Topology")
            elif name == "xredisclusterrefreshresult":
                projected, = re.findall(r"\(XL6RedisClusterRefreshResult\)\{r->(.*?)\};", refresh_unit, re.S)
                if actual[-2:] != ["HasNative", "HasMap"]:
                    raise ValueError("review Redis refresh future and map presence")
                actual[-2:] = ["Native", "Map"]
                if re.findall(r"r->(\w+)", "r->" + projected) != actual:
                    raise ValueError("review Redis Cluster refresh result fields")
            elif name == "xredisclusternodesconfig":
                projected, = re.findall(r"\(XL6RedisClusterNodesConfig\)\{(.*?)\};", nodes_unit, re.S)
                native, = re.findall(r"xredisclusternodesconfig options = \{(.*?)\};", nodes_unit, re.S)
                if (re.findall(r"config\.(\w+)", projected) != actual or re.findall(r"config->(\w+)", native) != actual
                        or "nodesAuthorize, nodesConnect, nodesDrop, cache" not in native):
                    raise ValueError("review Redis Cluster node configuration")
                actual += ["Authorize", "Connect", "Drop", "Data"]
            elif name == "xredisclusterrouteresult":
                projected, = re.findall(r"\(XL6RedisClusterRouteResult\)\{(.*?)\};", route_unit, re.S)
                if re.findall(r"result->(\w+)", projected) != actual:
                    raise ValueError("review Redis Cluster route result fields")
            elif name == "xredissentinelconfig":
                projected, = re.findall(r"\(XL6RedisSentinelConfig\)\{(.*?)\};", discovery, re.S)
                native, = re.findall(r"\(xredissentinelconfig\)\{(.*?)\};", discovery, re.S)
                if (re.findall(r"config->(\w+)", projected) != actual or re.findall(r"config->(\w+)", native) != actual
                        or "config->Size, service, config->SeedCount" not in native
                        or "discoverySeed, discoveryMaster, group" not in native):
                    raise ValueError("review Redis Sentinel factory configuration")
                actual[1:1] = ["Service"]
                actual += ["ConnectSeed", "ConnectMaster", "Data"]
            elif name == "xredissentinelresult":
                projected, = re.findall(r"\(XL6RedisSentinelResult\)\{(.*?)\};", discovery, re.S)
                if ("result.Endpoint.Port" not in projected or "*host = result.Endpoint.Host;" not in discovery
                        or '@c_output_view(2,"bytes") func result() as (SentinelResult,bytes?)' not in sentinel
                        or re.findall(r"result\.(\w+)", projected.replace("Endpoint.Port", "Port")) != actual):
                    raise ValueError("review Redis Sentinel discovery result")
                actual[actual.index("Port")] = "Endpoint"
            elif name == "xredissentinelpoolconfig":
                if (re.findall(r"output->(\w+) =", maintenance) != actual
                        or re.findall(r"options\.(\w+)", maintenance) != actual
                        or sorted(re.findall(r"options->(\w+)", maintenance)) != sorted(actual)
                        or "native.Notify = sentinelPoolNotify;" not in maintenance
                        or "native.Drop = sentinelPoolDrop;" not in maintenance):
                    raise ValueError("review Redis Sentinel pool configuration")
                actual += ["Notify", "Drop"]
            elif name == "xredissubscriptionsessionconfig":
                projected, = re.findall(r"\(XL6RedisSessionConfig\)\{(.*?)\};", session_unit, re.S)
                native, = re.findall(r"xredissubscriptionsessionconfig options = \{(.*?)\};", session_unit, re.S)
                if (re.findall(r"config\.(\w+)", projected) != actual or re.findall(r"config->(\w+)", native) != actual
                        or "config->Size, sessionConnect," not in native
                        or "handlers->Notify ? sessionNotify : NULL, sessionDrop, session, config->Protocol" not in native):
                    raise ValueError("review Redis session configuration")
                actual[1:1] = ["Connect", "Notify", "Drop", "Data"]
            elif name == "xredissubscriptionreplayresult":
                projected, = re.findall(r"\(XL6RedisSubscriptionReplayResult\)\{(.*?)\};", recovery_unit, re.S)
                actual = [key.removeprefix("Has") for key in actual]
                if re.findall(r"result\.(\w+)", projected) != actual or projected.count("!= NULL") != 2:
                    raise ValueError("review Redis replay result fields")
            elif name in ("xredisreadyresult", "xredisrequestresult", "xredistransactionresult", "xredissubscriberresult",
                          "xrediswatchresult", "xredisleaseresult", "xredisaskingresult"):
                projected, = re.findall(rf"\({typename}\)\{{((?:result->|requestResult\().*?)\}};", adapter, re.S)
                flags = sum(key.startswith("Has") for key in actual)
                actual = [key.removeprefix("Has") for key in actual]
                if re.findall(r"result->(\w+)", projected) != actual or projected.count("!= NULL") != flags:
                    raise ValueError("review Redis result fields")
        if actual != expected:
            raise ValueError(f"review {name} fields: {actual}, expected {expected}")
        fields[name] = actual
    return mapping, constants, fields


def lock_inputs(xrt, out):
    lock, index = (json.loads(p.read_bytes()) for p in (BASELINE, DEFAULT_OUT))
    product = lock["products"]["xredis"]
    header = product["declarationHeader"]
    revision = lock["revision"]
    if revision != index["revision"]:
        raise ValueError("rebuild the XRT inventory")
    items = [product["implementationHeader"], header, product["manifest"], lock["rootLicense"]]
    blobs = read_blobs(xrt, revision, [item["path"] for item in items])
    for item in items:
        if hashlib.sha256(blobs[item["path"]]).hexdigest() != item["sha256"]:
            raise ValueError(f"unexpected upstream input: {item['path']}")
    for key in (items[0], items[-1]):
        if sha256(PACKAGE / "vendor" / Path(key["path"]).name) != key["sha256"]:
            raise ValueError(f"restage upstream file: {key['path']}")
    table = dict(product="xredis", revision=revision, header=header, **inventory(blobs[header["path"]].decode("utf8")))
    path = out / "xredis.json"
    path.write_bytes(render(table))
    if sha256(path) != index["products"]["xredis"]["inventorySha256"]:
        raise ValueError("xredis inventory changed")
    return table


def audit(xrt, sdk, out):
    out.mkdir(parents=True)
    table = lock_inputs(xrt, out)
    env = dict(os.environ)
    flags = ["gcc", "-std=gnu11", "-O2", "-Wall", "-Wextra", "-Werror", "-I", sdk, "-I", PACKAGE / "include"]
    manifest = json.loads((PACKAGE / "xlang.package.json").read_bytes())
    mapping, constants, fields = language_mapping(table, manifest)
    single = (PACKAGE / "vendor/xredis.h").read_text(encoding="utf8")
    # The feature table normally precedes declarations in an upstream build.
    modules = sorted(set(re.findall(r"^#define (XRT_MODULE_\w+)", single, re.M)))
    full = out / "full.c"
    write_text(full, "".join("#define " + key + "\n" for key in modules) +
               '#include <xrt.h>\n#define XREDIS_MODULE_ALL\n#define XREDIS_IMPLEMENTATION\n#include "../vendor/xredis.h"\n')
    probe = out / "abi.c"
    # The declaration probe compares unsigned sentinels through long long.
    witness = {k: "-1" if v == "18446744073709551615" else v for k, v in constants.items()}
    witness.update(re.findall(r"^export const c_u?int ((?:XWAIT|XNET_FAMILY)_\w+) = (-?\d+)$",
                              (PACKAGE / "src/client.xl").read_text(encoding="utf8"), re.M))
    write_text(probe, declaration_probe(table, witness, include='#include "full.c"', api="XREDIS_API"))
    run([*flags, "-fsyntax-only", probe], out, env)
    catalog = set(re.findall(r"^XL6_HOST_XRT_SYMBOL\((\w+)\)$", HOST.read_text(encoding="utf8"), re.M))

    def compile_object(source, obj, options, expected):
        run([*flags, *options, "-c", source, "-o", obj], out, env, timeout=240)
        symbols = run(["nm", "-g", "--defined-only", obj], out, env)
        public = set(re.findall(r"^\w+\s+T\s+(xredis[A-Z]\w+)$", symbols, re.M))
        if delta := public ^ expected:
            raise ValueError(f"unexpected exports in {obj.name}: {sorted(delta)}")
        imports = xrt_imports(obj, out, env)
        return dict(exports=sorted(public), resident=sorted(catalog.intersection(imports)),
                    missing=sorted(set(imports) - catalog), objectSha256=sha256(obj))

    complete = compile_object(full, out / "full.o", [], table["functions"].keys())
    options = ["-D" + key for key in manifest["artifact"]["xrtModules"]]
    candidate = compile_object(PACKAGE / "native/xredis.c", out / "codec.o", options, mapping.keys())
    if candidate["missing"]:
        raise ValueError("Redis codec requires missing host symbols")
    result = dict(revision=table["revision"], sdkSha256=sha256(sdk / "xrt.h"), hostSha256=sha256(HOST),
                  inventorySha256=sha256(out / "xredis.json"), probeSha256=sha256(probe), unitSha256=sha256(full),
                  compiler=run(["gcc", "--version"], out, env).splitlines()[0], coreModules=modules,
                  counts={key: len(table[key]) for key in ("functions", "aliases", "records", "macros",
                                                           "enumerators", "callbacks", "callbackFields")},
                  fields=sum(len(list(field_names(r[0].get("fieldDeclarations", [])))) for r in table["records"].values()),
                  diagnostic=complete, codec=candidate, mapping=mapping, constants=constants, codecFields=fields,
                  mappedCallbacks=sorted(selected(table["callbacks"])),
                  unmapped=sorted(table["functions"].keys() - mapping.keys()))
    write_text(out / "report.json", json.dumps(result, indent=2, sort_keys=True) + "\n")
    return result


def check_installed(package):
    artifact = json.loads((PACKAGE / "xlang.package.json").read_bytes())["artifact"]
    for name in (*artifact["xlSources"], *(p for p in artifact["cSources"] if p != "native/xredis.c"),
                 *(p.relative_to(PACKAGE) for p in (PACKAGE / "include").glob("*.h")), "vendor/xredis.h", "vendor/LICENSE",
                 *(p.relative_to(PACKAGE) for p in (PACKAGE / "native").glob("*.inc")),
                 "examples/fixtures/tls_lesson_identity.xl",
                 *(f"examples/{name}.xl" for name in EXAMPLES)):
        if sha256(package / name) != sha256(PACKAGE / name):
            raise ValueError(f"restage the native xredis package before testing {name}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("xl", "out", "xrt"):
        parser.add_argument("--" + name, type=Path, required=True)
    parser.add_argument("--source", action="store_true")
    args = parser.parse_args()
    xl, out = args.xl.resolve(), args.out.resolve()
    try:
        out.mkdir(parents=True)
        if not args.source:
            check_installed(xl.parent / "extlibs/xredis")
        audit(args.xrt.resolve(), xl.parent / "include", out / "audit")
        verify(xl, out / "runs", args.source, 180, source_root=PACKAGE, peers=("xredis",),
               contracts=CONTRACTS, examples=EXAMPLES)
    except (ValueError, KeyError, OSError, RuntimeError, subprocess.TimeoutExpired) as error:
        parser.exit(1, f"xredis verification failed: {error}\n")


if __name__ == "__main__":
    main()
