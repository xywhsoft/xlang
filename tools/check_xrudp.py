"""Audit all XRUDP declarations and verify wire, datagram, recovery, stream, address, cipher, Noise, handshake, session, endpoint and future contracts with xl."""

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


PACKAGE = BINDINGS / "xrudp"
HOST = ROOT / "src/runtime/xl6_host_xrt_symbols.h"
CONTRACTS = {
    "endpoint_contract": "xrudp endpoint defaults and loopback passed",
    "endpoint_owner": "xrudp endpoint io retains callbacks until final close passed",
    "endpoint_lifetime": "xrudp endpoint independent references, expired callbacks and engine-free snapshots passed",
    "endpoint_limits": "xrudp endpoint worker, fixed lengths, listener policy and limits passed",
    "endpoint_eof": "xrudp late EOF after endpoint close passed",
    "endpoint_peer": "xrudp endpoint trusted loopback, peer transfer, expiry and closed snapshots passed",
    "endpoint_tasks": "xrudp endpoint task admission, deferred cancellation, ordering and expiry passed",
    "endpoint_future": "xrudp endpoint future cancellation, cross-thread submission, retained quota and read lifetime passed",
    "endpoint_allocations": "xrudp endpoint allocation failure sweep and unique terminal callback passed",
    "endpoint_checks": "xrudp endpoint authenticated candidate limits, duplicate rejection and cancellation passed",
    "endpoint_messages": "xrudp endpoint message stream, truncation retry, FIN and scoped hints passed",
    "endpoint_datagrams": "xrudp endpoint ordered datagram, readable hint and intact short read passed",
    "session_contract": "xrudp session authenticated role and credit, failed move retry, unique transfer and default stream passed",
    "session_allocations": "xrudp session construction fault sweep, cipher retry and allocation-free write and state passed",
    "session_callbacks": "xrudp session send exceptions, admission retry, expired packet, reentrant close and terminal failure passed",
    "session_paths": "xrudp session path callback rollback, borrowed address, challenge and migration passed",
    "session_messages": "xrudp session message framing, short read retry, reliable EOF and retirement passed",
    "session_datagrams": "xrudp session ordered datagrams, truncation, packet ACK and concurrent reliable traffic passed",
    "session_stop": "xrudp session byte stream, partial read, independent STOP and RESET, default stop and ACK passed",
    "session_shutdown": "xrudp session drain declarations, blocked writes, explicit peer shutdown and final ACK passed",
    "session_owner": "xrudp session exclusive transfer, thread affinity, clock regression, sticky abort and stale alias passed",
    "session_abandon": "xrudp session cycle with both send registrations and a blocked packet prepared for retirement",
    "handshake_contract": "xrudp complete handshake, parameter binding, final proof and unique transfer at packet two passed",
    "handshake_parameters": "xrudp transport parameter defaults, wire vector and malformed lengths passed",
    "handshake_clock": "xrudp cached flights, backoff, short output, clock regression and absolute timeout passed",
    "handshake_retry": "xrudp cookie rotation, context binding, duplicate proofs and final reply cache passed",
    "handshake_callbacks": "xrudp handshake callback rejection, error propagation, reentry and occupied-slot guards passed",
    "handshake_allocations": "xrudp handshake allocation-free challenge and rejection, slot reuse, retained progress and transfer retry passed",
    "handshake_owner": "xrudp handshake bounds, null versus empty keys, thread affinity and expired slots passed",
    "handshake_abandon": "xrudp handshake callback cycle with pending proof prepared for module retirement",
    "noise_contract": "xrudp Noise IK verified transcript, peer parameters and one-way cipher handoff passed",
    "noise_callbacks": "xrudp Noise trust decisions, callback failures, reentry and borrowed peer lifetime passed",
    "noise_allocations": "xrudp Noise constructor rollback and single successful cipher transfer under allocation failures passed",
    "noise_limits": "xrudp Noise output boundaries, flight order, retransmission and parameter limits passed",
    "noise_trust": "xrudp Noise trust callback runs only after key proof, prologue and pin checks passed",
    "noise_owner": "xrudp Noise key extents, invalid configurations, thread affinity and closed aliases passed",
    "noise_abandon": "xrudp Noise callback cycles with unfinished handshakes prepared for module retirement",
    "cipher_contract": "xrudp cipher reference packet, inspection, admission and duplicate handling passed",
    "cipher_overlap": "xrudp overlapping seal, inspect and open with checked byte ranges passed",
    "cipher_rotation": "xrudp packet limit, rekey, delayed delivery, confirmation and retirement passed",
    "cipher_failures": "xrudp packet protection failure preserves replay state, counters and destination passed",
    "cipher_limits": "xrudp cipher key extents, direction separation, IDs and packet bounds passed",
    "cipher_owner": "xrudp cipher thread affinity, key snapshots and expired alias rejection passed",
    "cipher_allocations": "xrudp cipher constructor rollback and allocation-free protection and cookie operations passed",
    "cookie_contract": "xrudp address cookie reference output, age boundaries and key rotation passed",
    "cookie_limits": "xrudp cookie size, scope, key extent and hash binding passed",
    "stun_contract": "xrudp STUN transaction and address passed",
    "stun_vectors": "xrudp STUN independent IPv4 and IPv6 vectors, truncated input and short output passed",
    "stun_attributes": "xrudp STUN required attributes, integrity presence and address constraints passed",
    "discovery_contract": "xrudp discovery requires admission and the configured source before publishing a mapping",
    "discovery_clock": "xrudp discovery reoffers, backoff, absolute timeout and failed reinitialization passed",
    "discovery_error": "xrudp discovery ignores unmatched transactions and reports remote errors passed",
    "punch_contract": "xrudp punch fairness, indication admission, hard route failure and candidate snapshots passed",
    "punch_limits": "xrudp punch invalid input, retries, six admissions and absolute deadline passed",
    "address_owner": "xrudp address job owner checks, aliases and snapshot lifetime passed",
    "address_allocations": "xrudp address constructor rollback and allocation-free wire and admission operations passed",
    "receive_contract": "xrudp receive holes, overlap, credit and final offsets passed",
    "receive_batch": "xrudp multi-stream preflight, aggregate credit and atomic overlap rejection passed",
    "receive_stop": "xrudp local stop, discarded offsets, reset and credit release passed",
    "transmit_contract": "xrudp send credit, probes, out-of-order feedback and empty FIN passed",
    "transmit_capacity": "xrudp partial writes, atomic framing, loss, retry and cancel passed",
    "message_contract": "xrudp split headers, exact consumption, unread tails, short output and empty messages passed",
    "message_errors": "xrudp sticky decoder errors, retained prefix counts and reset passed",
    "stream_owner": "xrudp cross-thread access, unequal columns, expired receivers and selected prefixes passed",
    "stream_allocations": "xrudp stream allocation rollback, batch failure atomicity and allocation-free single frames passed",
    "stream_limits": "xrudp stream allocation bounds, invalid constructors and frame limits passed",
    "ack_contract": "xrudp ACK ranges passed",
    "timing_contract": "xrudp RTT estimates, snapshots, invalid delays and saturated backoff passed",
    "sent_contract": "xrudp ACK preflight, event capacity, retry and finality passed",
    "sent_retire": "xrudp retired prefix, path change, MTU discard and atomic cancellation passed",
    "congestion_contract": "xrudp pacing, congestion batch, recovery and collapse passed",
    "recovery_batch": "xrudp combined ACK and loss feedback under New Reno and CUBIC passed",
    "sent_limits": "xrudp unsent gaps, future ACKs, bounded metadata and probe reserve passed",
    "recovery_allocations": "xrudp recovery constructor rollback and allocation-free feedback passed",
    "recovery_owner": "xrudp thread ownership, expired outputs and independent terminal events passed",
    "wire_contract": "xrudp packet golden bytes, truncation, ranges and unchanged destinations passed",
    "frame_contract": "xrudp frame iteration, bounds and cursor preservation passed",
    "replay_contract": "xrudp replay shifts, high water and word bounds passed",
    "buffer_contract": "xrudp protected buffers passed",
    "datagram_contract": "xrudp datagram contract passed",
    "datagram_errors": "xrudp configuration, backpressure, clocks, expiry and trimming passed",
    "datagram_latest": "xrudp immutable tickets, retained snapshots, replacement and abort passed",
    "datagram_arrival": "xrudp receive admission, stale suppression, retry and empty records passed",
    "owner_contract": "xrudp creator thread and alias invalidation passed",
    "allocation_contract": "xrudp allocation rollback, snapshot retry and fixed-memory operations passed",
}
EXAMPLES = {
    "endpoint_bind": "loopback port assigned and closed",
    "endpoint_byte": "received one byte over loopback",
    "endpoint_chunks": "received hello before EOF",
    "endpoint_future_read": "future retained one byte after close",
    "session_budget": "default stream capacity 1\nextra stream needs capacity true\nlarger native reservation true",
    "session_transfer": "queued bytes 5\npacket before poll false\nreceived hello true",
    "session_retry": "local queue full 1\nadmitted packets 0\nsend attempts 2\nunique bytes 3",
    "session_message": "message bytes 5\nmessage intact true",
    "transport_parameters": "default message limit 0\nmessage limit 4096\nidle timeout ms 30000",
    "hello_timer": "hello bytes 144\nretry at us 250000\nwaiting true\nidentical true\nnext retry us 750000",
    "handshake_proof": "challenge bytes 136\nproof pending true\nfirst application packet 2",
    "noise_first": "first bytes 99\nwaiting for reply true\nnew bytes 0",
    "noise_policy": "peer verified true\ncomplete before reply false",
    "noise_parameters": "version accepted true\ncomplete true\nreply bytes 2",
    "packet_protection": "protected bytes 68\nafter inspect 0\nafter open 1\nsame frame true",
    "packet_budget": "limited true\nepoch and next number 2 2\nawaiting confirmation true",
    "cookie_age": "valid at limit true\nexpired one microsecond later true",
    "stun_packet": "request bytes 28\ntransaction ends 7 42\nfingerprint true",
    "discovery_retry": "same offer true\nstill pending true\nattempts and next time 1 500010",
    "discovery_mapping": "server port 3478\nmapped port 40000",
    "candidate_turns": "time and port 0 31001\ntime and port 50000 31002\ncancelled true",
    "fill_gap": "charged and stored 6 3\nready false\nadditional credit 0\nin order true\nclean EOF true",
    "send_credit": "queued and sendable 4 2\ncredit used 2\nnext offset and size 2 2\ncarries FIN true",
    "batch_credit": "unchanged true\ncredit required 6\nstreams and bytes 2 6",
    "message_tail": "consumed 6\nfirst message true\nempty message true\nclean EOF true",
    "packet": "packet bytes 51\nsame payload true",
    "frames": "frames 2\nbody bytes 0\nbody bytes 2",
    "replay": "new true\nlargest before 0\nlargest after 42\nduplicate true",
    "send_ticket": "sequence 1\nready true\nsent 1",
    "read_retry": "required 5\nsame ticket true\nreceived true",
    "latest": "latest 3\nreplaced 1\nstale 1\nexpired 1",
    "ack_ranges": "ranges before 2\nmerged 5 7\nlargest at 101",
    "round_trip": "initial us 1024000\nmeasured us 40000\ntimeout us 145000\nafter backoff us 290000",
    "ack_commit": "events needed 1\ntag 42\nbytes acknowledged 120",
    "pacing": "send at us 0\nsend at us 0\nsend at us 10000",
}
MODULES = ("WIRE", "DATAGRAM", "ACK", "TIMING", "SENT", "CONGESTION", "RECEIVE", "TRANSMIT", "MESSAGE",
           "STUN", "DISCOVERY", "PUNCH", "CRYPTO", "COOKIE", "NOISE", "HANDSHAKE", "SESSION",
           "ENDPOINT", "ENDPOINT_FUTURE")


def lock_inputs(xrt, out):
    lock, index = (json.loads(p.read_bytes()) for p in (BASELINE, DEFAULT_OUT))
    product = lock["products"]["xrudp"]
    header = product["declarationHeader"]
    revision = lock["revision"]
    if revision != index["revision"]:
        raise ValueError("rebuild the XRT inventory")
    items = [product["implementationHeader"], header, product["manifest"], *product["licenses"], lock["rootLicense"]]
    blobs = read_blobs(xrt, revision, [item["path"] for item in items])
    for item in items:
        if hashlib.sha256(blobs[item["path"]]).hexdigest() != item["sha256"]:
            raise ValueError(f"unexpected upstream input: {item['path']}")
    for key in (items[0], *items[3:]):
        if sha256(PACKAGE / "vendor" / Path(key["path"]).name) != key["sha256"]:
            raise ValueError(f"restage upstream file: {key['path']}")
    table = dict(product="xrudp", revision=revision, header=header, **inventory(blobs[header["path"]].decode("utf8")))
    path = out / "xrudp.json"
    path.write_bytes(render(table))
    if sha256(path) != index["products"]["xrudp"]["inventorySha256"]:
        raise ValueError("xrudp inventory changed")
    return table


def selected(items):
    guards = {f"if defined(XRUDP_FEATURE_RUDP_{module})" for module in MODULES}
    return {name: rows for name, rows in items.items() if guards.intersection(rows[0]["guards"])}


# Native function names come from the inventory. The binding targets and
# physical arguments below are independent of the declarations being tested.
# Empty call expressions denote direct declarations.
OPERATIONS = {
    "EndpointAsyncState": ("Endpoint.asyncState", "xl6RudpEndpointAsyncState", "e, state"),
    "EndpointBind": ("Endpoint.bind", "xl6RudpEndpointBind", "worker, local, &options, &events, registration, &endpoint"),
    "EndpointCheck": ("Endpoint.check", "xrtRudpEndpointCheck", ""),
    "EndpointCheckCancel": ("Endpoint.checkCancel", "xrtRudpEndpointCheckCancel", ""),
    "EndpointCheckInfo": ("Endpoint.checkInfo", "xl6RudpEndpointCheckInfo", "e, output"),
    "EndpointClose": ("Endpoint.close", "xrtRudpEndpointClose", ""),
    "EndpointConfigInit": ("Endpoint.configInit", "xl6RudpEndpointConfigInit", "&defaults"),
    "EndpointConnect": ("Endpoint.connect", "xl6RudpEndpointConnect", "e, remote, &config, output"),
    "EndpointDestroy": ("Endpoint.release", "xrtRudpEndpointDestroy", "raw"),
    "EndpointDiscover": ("Endpoint.discover", "xl6RudpEndpointDiscover", "e, server, timeout, fingerprint, finishDiscovery, job, id"),
    "EndpointDiscoveryCancel": ("Endpoint.discoveryCancel", "xrtRudpEndpointDiscoveryCancel", ""),
    "EndpointInfo": ("Endpoint.info", "xl6RudpEndpointInfo", "e, output"),
    "EndpointPunch": ("Endpoint.punch", "xl6RudpEndpointPunch", "e, candidates, count, timeout, finishPunch, job, id"),
    "EndpointPunchCancel": ("Endpoint.punchCancel", "xrtRudpEndpointPunchCancel", ""),
    "EndpointRef": ("Endpoint.retain", "xl6RudpEndpointRef", "e"),
    "EndpointState": ("Endpoint.state", "xrtRudpEndpointState", ""),
    "OperationInit": ("OperationFuture.operationInit", "xl6RudpOperationInit", "&defaults"),
    "PeerAbort": ("Peer.abort", "xrtRudpPeerAbort", ""),
    "PeerDatagramChannelState": ("Peer.datagramChannelState", "xl6RudpPeerDatagramChannelState", "peer, channel, state"),
    "PeerDatagramConfigure": ("Peer.datagramConfigure", "xrtRudpPeerDatagramConfigure", ""),
    "PeerDatagramPeek": ("Peer.datagramPeek", "xl6RudpPeerDatagramPeek", "peer, info"),
    "PeerDatagramRead": ("Peer.datagramRead", "xl6RudpPeerDatagramRead", "peer, output, capacity, info"),
    "PeerDatagramWrite": ("Peer.datagramWrite", "xl6RudpPeerDatagramWrite", "peer, channel, data, size, lifetimeUs, sequence"),
    "PeerDestroy": ("Peer.release", "xrtRudpPeerDestroy", "raw"),
    "PeerFinish": ("Peer.finish", "xrtRudpPeerFinish", ""),
    "PeerInfo": ("Peer.info", "xl6RudpPeerInfo", "p, info, address"),
    "PeerMessagePeek": ("Peer.messagePeek", "xl6RudpPeerMessagePeek", "peer, id, size"),
    "PeerMessageRead": ("Peer.messageRead", "xl6RudpPeerMessageRead", "peer, id, output, capacity, size"),
    "PeerMessageWrite": ("Peer.messageWrite", "xrtRudpPeerMessageWrite", ""),
    "PeerProbePath": ("Peer.probePath", "xrtRudpPeerProbePath", ""),
    "PeerRead": ("Peer.read", "xl6RudpPeerRead", "peer, output, capacity, read"),
    "PeerRef": ("Peer.retain", "xl6RudpPeerRef", "p"),
    "PeerSessionState": ("Peer.sessionState", "xl6RudpPeerSessionState", "peer, state"),
    "PeerShutdown": ("Peer.shutdown", "xrtRudpPeerShutdown", ""),
    "PeerState": ("Peer.state", "xrtRudpPeerState", ""),
    "PeerStop": ("Peer.stop", "xrtRudpPeerStop", ""),
    "PeerStreamFinish": ("Peer.streamFinish", "xrtRudpPeerStreamFinish", ""),
    "PeerStreamOpen": ("Peer.streamOpen", "xl6RudpPeerStreamOpen", "peer, config, id"),
    "PeerStreamRead": ("Peer.streamRead", "xl6RudpPeerStreamRead", "peer, id, output, capacity, read"),
    "PeerStreamReset": ("Peer.streamReset", "xrtRudpPeerStreamReset", ""),
    "PeerStreamRetire": ("Peer.streamRetire", "xrtRudpPeerStreamRetire", ""),
    "PeerStreamState": ("Peer.streamState", "xl6RudpPeerStreamState", "peer, id, state"),
    "PeerStreamStop": ("Peer.streamStop", "xrtRudpPeerStreamStop", ""),
    "PeerStreamWrite": ("Peer.streamWrite", "xl6RudpPeerStreamWrite", "peer, id, data, size, written"),
    "PeerSubmitAsync": ("Peer.submitAsync", "xl6RudpPeerSubmitAsync", "peer, &request"),
    "PeerWrite": ("Peer.write", "xl6RudpPeerWrite", "peer, data, size, written"),
    "SessionConfigInit": ("Session.configInit", "xrtRudpSessionConfigInit", ""),
    "StreamConfigInit": ("Session.streamConfigInit", "xrtRudpStreamConfigInit", ""),
    "SessionAllocationSize": ("Session.allocationSize", "xl6RudpSessionAllocationSize", "config, size"),
    "SessionCreate": ("Session.open", "xl6RudpSessionCreate", "config, cipher->Native, now, sendPacket, slot, &slot->Native"),
    "SessionDestroy": ("Session.close", "xl6RudpSessionDrop", "slot->Native"),
    "SessionState": ("Session.state", "xl6RudpSessionState", "session->Native, state"),
    "SessionEnablePaths": ("Session.enablePaths", "xl6RudpSessionEnablePaths", "slot->Native, verified, sendPath"),
    "SessionProbePath": ("Session.probePath", "xl6RudpSessionProbePath", "session->Native, candidate, nowUs"),
    "SessionPathInput": ("Session.pathInput", "xl6RudpSessionPathInput", "session->Native, source, packet, size, nowUs"),
    "SessionWrite": ("Session.write", "xl6RudpSessionWrite", "session->Native, data, size, written"),
    "SessionFinish": ("Session.finish", "xl6RudpSessionFinish", "session->Native"),
    "SessionShutdown": ("Session.shutdown", "xl6RudpSessionShutdown", "session->Native, timeoutMs"),
    "SessionRead": ("Session.read", "xl6RudpSessionRead", "session->Native, output, capacity, read"),
    "SessionStreamOpen": ("Session.streamOpen", "xl6RudpSessionStreamOpen", "session->Native, config, id"),
    "SessionStreamState": ("Session.streamState", "xl6RudpSessionStreamState", "session->Native, id, state"),
    "SessionStreamWrite": ("Session.streamWrite", "xl6RudpSessionStreamWrite", "session->Native, id, data, size, written"),
    "SessionStreamRead": ("Session.streamRead", "xl6RudpSessionStreamRead", "session->Native, id, output, capacity, read"),
    "SessionMessageWrite": ("Session.messageWrite", "xl6RudpSessionMessageWrite", "session->Native, id, data, size"),
    "SessionMessagePeek": ("Session.messagePeek", "xl6RudpSessionMessagePeek", "session->Native, id, size"),
    "SessionMessageRead": ("Session.messageRead", "xl6RudpSessionMessageRead", "session->Native, id, output, capacity, size"),
    "SessionStreamFinish": ("Session.streamFinish", "xl6RudpSessionStreamFinish", "session->Native, id"),
    "SessionStreamReset": ("Session.streamReset", "xl6RudpSessionStreamReset", "session->Native, id, reason"),
    "SessionStop": ("Session.stop", "xl6RudpSessionStop", "session->Native, reason"),
    "SessionStreamStop": ("Session.streamStop", "xl6RudpSessionStreamStop", "session->Native, id, reason"),
    "SessionStreamRetire": ("Session.streamRetire", "xl6RudpSessionStreamRetire", "session->Native, id"),
    "SessionStreamNextEvent": ("Session.streamNextEvent", "xl6RudpSessionStreamNextEvent", "session->Native, event"),
    "SessionDatagramConfigure": ("Session.datagramConfigure", "xl6RudpSessionDatagramConfigure", "session->Native, channel"),
    "SessionDatagramChannelState": ("Session.datagramChannelState", "xl6RudpSessionDatagramChannelState", "session->Native, channel, state"),
    "SessionDatagramWrite": ("Session.datagramWrite", "xl6RudpSessionDatagramWrite", "session->Native, channel, data, size, nowUs, deadlineUs, sequence"),
    "SessionDatagramPeek": ("Session.datagramPeek", "xl6RudpSessionDatagramPeek", "session->Native, info"),
    "SessionDatagramRead": ("Session.datagramRead", "xl6RudpSessionDatagramRead", "session->Native, output, capacity, nowUs, info"),
    "SessionInput": ("Session.input", "xl6RudpSessionInput", "session->Native, packet, size, nowUs"),
    "SessionPoll": ("Session.poll", "xl6RudpSessionPoll", "session->Native, nowUs, dueUs"),
    "SessionAbort": ("Session.abort", "xl6RudpSessionAbort", "session->Native, (xrudpresult)reason"),
    "ParametersDefault": ("Handshake.parametersDefault", "xrtRudpParametersDefault", ""),
    "ParametersEncode": ("Handshake.parametersEncode", "xrtRudpParametersEncode", ""),
    "ParametersDecode": ("Handshake.parametersDecode", "xl6RudpParametersDecode", "input, size, output"),
    "HandshakeAllocationSize": ("Handshake.allocationSize", "xrtRudpHandshakeAllocationSize", ""),
    "HandshakeCreate": ("Handshake.start", "xl6RudpHandshakeCreate", "&native, now, &owner->Native"),
    "HandshakeRetry": ("Handshake.retry", "xl6RudpHandshakeRetry", "key, scope, local, source, now, hello, size, output, capacity, written"),
    "HandshakeAccept": ("Handshake.accept", "xl6RudpHandshakeAccept", "&native, key, NULL, source, now, packet, size, &owner->Native"),
    "HandshakeInput": ("Handshake.input", "xl6RudpHandshakeInput", "owner->Native, packet, size, now"),
    "HandshakeNext": ("Handshake.next", "xl6RudpHandshakeNext", "owner->Native, now, output, capacity, written, due"),
    "HandshakeInfo": ("Handshake.info", "xl6RudpHandshakeInfo", "owner->Native, info"),
    "HandshakeTakeCipher": ("Handshake.takeCipher", "xl6RudpHandshakeTakeCipher", "owner->Native, &output->Native"),
    "HandshakeDestroy": ("Handshake.close", "xl6RudpHandshakeDrop", "owner->Native"),
    "NoiseAllocationSize": ("Noise.allocationSize", "xrtRudpNoiseAllocationSize", ""),
    "NoiseCreate": ("Noise.open", "xl6RudpNoiseCreate", "&config, output"),
    "NoiseDestroy": ("Noise.close", "xrtRudpNoiseDestroy", "raw"),
    "NoiseInfo": ("Noise.info", "xl6RudpNoiseInfo", "noise, output"),
    "NoiseWrite": ("Noise.write", "xl6RudpNoiseWrite", "noise, input, size, output, capacity, written"),
    "NoiseRead": ("Noise.read", "xrtRudpNoiseRead", ""),
    "NoisePeerParameters": ("Noise.peerParameters", "xl6RudpNoisePeerParameters", "noise, output, capacity, written"),
    "NoiseCreateCipher": ("Noise.createCipher", "xl6RudpNoiseCreateCipher", "noise, local, peer, limit, &output->Native"),
    "CipherAllocationSize": ("Cipher.allocationSize", "xrtRudpCipherAllocationSize", ""),
    "CipherCreate": ("Cipher.fromKeys", "xl6RudpCipherCreate", "send, receive, local, peer, limit, &output->Native"),
    "CipherDestroy": ("Cipher.close", "xl6RudpCipherDrop", "cipher->Native"),
    "CipherState": ("Cipher.state", "xl6RudpCipherState", "cipher->Native, state"),
    "CipherSeal": ("Cipher.seal", "xl6RudpCipherSeal", "cipher->Native, input, size, output, capacity, written"),
    "CipherOpen": ("Cipher.open", "xl6RudpCipherOpen", "cipher->Native, input, size, output, capacity, written"),
    "CipherInspect": ("Cipher.inspect", "xl6RudpCipherInspect", "cipher->Native, input, size, output, capacity, written"),
    "CipherUpdateKey": ("Cipher.updateKey", "xl6RudpCipherUpdateKey", "cipher->Native"),
    "CipherRetirePrevious": ("Cipher.retirePrevious", "xl6RudpCipherRetirePrevious", "cipher->Native"),
    "CookieCreate": ("Cookie.issue", "xl6RudpCookieCreate", "key, scope, hash, address, now, output, capacity"),
    "CookieVerify": ("Cookie.verify", "xl6RudpCookieVerify", "current, NULL, scope, hash, address, now, age, cookie, size"),
    "StunDecode": ("Stun.decode", "xl6RudpStunDecode", "data, size, message"),
    "StunRequest": ("Stun.request", "xl6RudpStunRequest", "transaction, fingerprint, output, capacity, written"),
    "StunIndication": ("Stun.indication", "xl6RudpStunIndication", "transaction, fingerprint, output, capacity, written"),
    "StunResponse": ("Stun.response", "xl6RudpStunResponse", "transaction, mapped, fingerprint, output, capacity, written"),
    "StunError": ("Stun.error", "xl6RudpStunError", "transaction, code, unknown, count, fingerprint, output, capacity, written"),
    "DiscoveryInit": ("Discovery.init", "xrtRudpDiscoveryInit", ""),
    "DiscoveryNext": ("Discovery.next", "xl6RudpDiscoveryNext", "job, now, output, capacity, written, next"),
    "DiscoverySent": ("Discovery.sent", "xrtRudpDiscoverySent", ""),
    "DiscoveryInput": ("Discovery.input", "xrtRudpDiscoveryInput", ""),
    "DiscoveryCancel": ("Discovery.cancel", "xrtRudpDiscoveryCancel", ""),
    "DiscoveryState": ("Discovery.state", "xl6RudpDiscoveryState", "job, state"),
    "PunchInit": ("Punch.init", "xrtRudpPunchInit", ""),
    "PunchNext": ("Punch.next", "xl6RudpPunchNext", "job, now, output, capacity, written, target, index, next"),
    "PunchSent": ("Punch.sent", "xrtRudpPunchSent", ""),
    "PunchReject": ("Punch.reject", "xrtRudpPunchReject", ""),
    "PunchCancel": ("Punch.cancel", "xrtRudpPunchCancel", ""),
    "PunchState": ("Punch.state", "xl6RudpPunchState", "job, state"),
    "ReceiveDestroy": ("Receive.close", "xrtRudpReceiveDestroy", "raw"),
    "ReceiveAllocationSize": ("Receive.allocationSize", "xl6RudpReceiveAllocationSize", "capacity, output"),
    "ReceiveCreate": ("Receive.open", "xl6RudpReceiveCreate", "capacity, initialLimit, output"),
    "ReceiveState": ("Receive.state", "xl6RudpReceiveState", "stream, output"),
    "ReceiveRestart": ("Receive.restart", "xrtRudpReceiveRestart", ""),
    "ReceiveReady": ("Receive.ready", "xrtRudpReceiveReady", ""),
    "ReceiveCheck": ("Receive.check", "xl6RudpReceiveCheck", "stream, offset, data, size, fin, change"),
    "ReceivePush": ("Receive.push", "xl6RudpReceivePush", "stream, offset, data, size, fin, change"),
    "ReceiveCheckBatch": ("Receive.checkBatch", "xl6RudpReceiveCheckBatch", "frames, count, credit, change"),
    "ReceivePushBatch": ("Receive.pushBatch", "xl6RudpReceivePushBatch", "frames, count, credit, change"),
    "ReceiveRead": ("Receive.read", "xl6RudpReceiveRead", "stream, output, capacity, count"),
    "ReceivePeek": ("Receive.peek", "xl6RudpReceivePeek", "stream, offset, output, capacity, count"),
    "ReceiveExtend": ("Receive.extend", "xrtRudpReceiveExtend", ""),
    "ReceiveStop": ("Receive.stop", "xl6RudpReceiveStop", "stream, reason, change"),
    "ReceiveReset": ("Receive.reset", "xl6RudpReceiveReset", "stream, finalOffset, reason, change"),
    "TransmitDestroy": ("Transmit.close", "xrtRudpTransmitDestroy", "raw"),
    "TransmitAllocationSize": ("Transmit.allocationSize", "xl6RudpTransmitAllocationSize", "capacity, output"),
    "TransmitCreate": ("Transmit.open", "xl6RudpTransmitCreate", "capacity, peerLimit, output"),
    "TransmitState": ("Transmit.state", "xl6RudpTransmitState", "stream, output"),
    "TransmitRestart": ("Transmit.restart", "xrtRudpTransmitRestart", ""),
    "TransmitWrite": ("Transmit.write", "xl6RudpTransmitWrite", "stream, data, size, written"),
    "TransmitMessageWrite": ("Transmit.messageWrite", "xrtRudpTransmitMessageWrite", ""),
    "TransmitFinish": ("Transmit.finish", "xrtRudpTransmitFinish", ""),
    "TransmitSetLimit": ("Transmit.setLimit", "xrtRudpTransmitSetLimit", ""),
    "TransmitPeek": ("Transmit.peek", "xl6RudpTransmitPeek", "stream, probe, output, capacity, frame"),
    "TransmitMarkSent": ("Transmit.markSent", "xl6RudpTransmitMarkSent", "stream, offset, size, fin, change"),
    "TransmitResolve": ("Transmit.resolve", "xl6RudpTransmitResolve", "stream, offset, size, fin, acknowledged, change"),
    "TransmitCancel": ("Transmit.cancel", "xl6RudpTransmitCancel", "stream, change"),
    "MessageDestroy": ("Message.close", "xrtRudpMessageDestroy", "raw"),
    "MessageAllocationSize": ("Message.allocationSize", "xl6RudpMessageAllocationSize", "maximum, output"),
    "MessageCreate": ("Message.open", "xl6RudpMessageCreate", "maximum, output"),
    "MessageState": ("Message.state", "xl6RudpMessageState", "stream, output"),
    "MessageRestart": ("Message.restart", "xrtRudpMessageRestart", ""),
    "MessagePush": ("Message.push", "xl6RudpMessagePush", "stream, data, size, consumed"),
    "MessagePeek": ("Message.peek", "xl6RudpMessagePeek", "stream, size"),
    "MessageRead": ("Message.read", "xl6RudpMessageRead", "stream, output, capacity, size"),
    "MessageFinish": ("Message.finish", "xrtRudpMessageFinish", ""),
    "MessageReset": ("Message.reset", "xrtRudpMessageReset", ""),
    "AckSetInit": ("AckSet.init", "xrtRudpAckSetInit", ""),
    "AckSetContains": ("AckSet.contains", "xrtRudpAckSetContains", ""),
    "AckSetRecord": ("AckSet.record", "xrtRudpAckSetRecord", ""),
    "AckSetEncode": ("AckSet.encode", "xl6RudpAckSetEncode", "set, now, output, capacity, written"),
    "AckDecode": ("Ack.decode", "xl6RudpAckDecode", "data, size, ack"),
    "RttInit": ("Rtt.init", "xrtRudpRttInit", ""),
    "RttSample": ("Rtt.sample", "xrtRudpRttSample", ""),
    "RttPto": ("Rtt.pto", "xl6RudpRttPto", "state, backoff, &interval"),
    "RttLossDelay": ("Rtt.lossDelay", "xl6RudpRttLossDelay", "state, &interval"),
    "SentAllocationSize": ("SentWindow.allocationSize", "xl6RudpSentAllocationSize", "capacity, size"),
    "SentCreate": ("SentWindow.open", "xl6RudpSentCreate", "capacity, output"),
    "SentCreateAfter": ("SentWindow.openAfter", "xl6RudpSentCreateAfter", "capacity, retired, output"),
    "SentDestroy": ("SentWindow.close", "xrtRudpSentDestroy", "raw"),
    "SentState": ("SentWindow.state", "xl6RudpSentState", "window, output"),
    "SentCanRecord": ("SentWindow.canRecord", "xrtRudpSentCanRecord", ""),
    "SentCanRecordAck": ("SentWindow.canRecordAck", "xrtRudpSentCanRecordAck", ""),
    "SentRecord": ("SentWindow.record", "xrtRudpSentRecord", ""),
    "SentCheckAcknowledge": ("SentWindow.checkAcknowledge", "xl6RudpSentCheckAcknowledge", "window, ack, now, count, change"),
    "SentAcknowledge": ("SentWindow.acknowledge", "xl6RudpSentAcknowledge",
                        "window, ack, now, xl6RudpSentTail(batch), batch->Capacity - batch->Count, count, change"),
    "SentDetectLoss": ("SentWindow.detectLoss", "xl6RudpSentDetectLoss",
                       "window, delay, age, now, xl6RudpSentTail(batch), batch->Capacity - batch->Count, count"),
    "SentDiscardPath": ("SentWindow.discardPath", "xl6RudpSentDiscardPath",
                        "window, now, xl6RudpSentTail(batch), batch->Capacity - batch->Count, count"),
    "SentDiscardPacket": ("SentWindow.discardPacket", "xl6RudpSentDiscardPacket", "window, number, now, event"),
    "SentAbort": ("SentWindow.abort", "xl6RudpSentAbort",
                  "window, xl6RudpSentTail(batch), batch->Capacity - batch->Count, count"),
    "CongestionInit": ("Congestion.init", "xrtRudpCongestionInit", ""),
    "CongestionInitAlgorithm": ("Congestion.initAlgorithm", "xrtRudpCongestionInitAlgorithm", ""),
    "CongestionCanSend": ("Congestion.canSend", "xl6RudpCongestionCanSend", "state, now, rtt, bytes, flags, &due"),
    "CongestionOnSent": ("Congestion.onSent", "xrtRudpCongestionOnSent", ""),
    "CongestionApply": ("Congestion.apply", "xl6RudpCongestionApply",
                        "state, batch->Count ? batch->Items : NULL, batch->Count, now, limited"),
    "CongestionCollapse": ("Congestion.collapse", "xrtRudpCongestionCollapse", ""),
    "PacketDecode": ("Wire.packetDecode", "xl6RudpPacketDecode", "input, size, &packet"),
    "PacketEncode": ("Wire.packetEncode", "xl6RudpPacketEncode", "output, capacity, written, &h, payload, size"),
    "FrameNext": ("Wire.frameNext", "xl6RudpFrameNext", "input, size, &offset, &frame"),
    "FrameAppend": ("Wire.frameAppend", "xl6RudpFrameAppend",
                    "output ? (unsigned char*)output + offset : NULL, capacity - offset, written, "
                    "(xrudpframetype)type, flags, body, size"),
    "FramesValidate": ("Wire.framesValidate", "xl6RudpFramesValidate", "input, size, count"),
    "ReplayInit": ("Replay.init", "xrtRudpReplayInit", ""),
    "ReplayCheck": ("Replay.check", "xrtRudpReplayCheck", ""),
    "ReplayAccept": ("Replay.accept", "xrtRudpReplayAccept", ""),
    "DatagramConfigInit": ("Datagrams.configInit", "xrtRudpDatagramConfigInit", ""),
    "DatagramChannelInit": ("Datagrams.channelInit", "xrtRudpDatagramChannelInit", ""),
    "DatagramAllocationSize": ("Datagrams.allocationSize", "xl6RudpDatagramAllocationSize", "config, output"),
    "DatagramCreate": ("Datagrams.open", "xl6RudpDatagramCreate", "config, output"),
    "DatagramDestroy": ("Datagrams.close", "xrtRudpDatagramDestroy", "raw"),
    "DatagramAbort": ("Datagrams.abort", "xrtRudpDatagramAbort", ""),
    "DatagramConfigure": ("Datagrams.configure", "xrtRudpDatagramConfigure", ""),
    "DatagramChannelState": ("Datagrams.channelState", "xl6RudpDatagramChannelState", "pool, id, output"),
    "DatagramState": ("Datagrams.state", "xl6RudpDatagramState", "pool, output"),
    "DatagramWrite": ("Datagrams.write", "xl6RudpDatagramWrite", "pool, id, data, size, now, deadline, &value"),
    "DatagramMaintain": ("Datagrams.maintain", "xrtRudpDatagramMaintain", ""),
    "DatagramPeekSend": ("Datagrams.peekSend", "xl6RudpDatagramPeekSend", "pool, &view"),
    "DatagramSent": ("Datagrams.sent", "xrtRudpDatagramSent", ""),
    "DatagramTrimSend": ("Datagrams.trimSend", "xl6RudpDatagramTrimSend", "pool, maximum, count"),
    "DatagramInput": ("Datagrams.input", "xrtRudpDatagramInput", ""),
    "DatagramPeek": ("Datagrams.peek", "xl6RudpDatagramPeek", "pool, info"),
    "DatagramRead": ("Datagrams.read", "xl6RudpDatagramRead", "pool, output, capacity, now, info"),
}
DIRECT_RECORDS = {
    "EndpointInfo": "SocketAddress c_uchar[32] c_uchar[16] c_uint c_uint c_size c_size uint64 uint64 uint64 uint64 uint64 uint64 uint64 c_uint uint64 uint64 uint64 uint64 c_uint uint64 uint64 uint64 uint64 uint64 uint64",
    "CheckState": "SocketAddress[8] SocketAddress[8] c_uint c_uint c_uint c_uint uint64 c_uint bool",
    "AsyncState": "c_uint c_uint c_uint c_size c_size uint64 uint64 uint64 uint64 bool",
    "StreamState": ("c_uint c_uint c_ushort c_uchar c_uchar bool bool bool bool bool bool bool bool bool "
                    "bool bool bool c_uint c_uint uint64 uint64 uint64 c_uint MessageState ReceiveState "
                    "TransmitState"),
    "MtuState": ("c_uint c_uint c_uint c_uint c_uint uint64 uint64 uint64 uint64 uint64 uint64 uint64 "
                 "uint64 uint64 uint64 c_uint bool bool"),
    "SessionConfig": ("Parameters Parameters DatagramConfig c_uint c_uint c_uint c_uint c_uint c_uint uint64 "
                      "uint64 uint64 uint64 bool uint64 c_uint"),
    "StreamEvent": "c_uint c_uint",
    "ShutdownState": "c_uint c_uint c_uint c_uint uint64 uint64 bool bool bool bool bool bool bool bool",
    "StreamConfig": "c_uchar c_uchar c_ushort",
    "PathState": ("Address Address c_uint uint64 uint64 uint64 uint64 uint64 uint64 uint64 uint64 uint64 "
                  "uint64 c_uint c_uint c_uint bool bool"),
    "SessionState": ("c_uint ShutdownState PathState MtuState ReceiveState TransmitState SentState CongestionState "
                     "RttState DatagramState uint64 uint64 uint64 c_uint uint64 uint64 uint64 uint64 uint64 "
                     "uint64 uint64 uint64 uint64 uint64 uint64 uint64 uint64 uint64 uint64 c_uint c_uint "
                     "c_uint c_uint c_uint c_uint c_uint c_uint c_uint bool bool bool bool bool"),
    "Parameters": "uint64 " + "c_uint " * 6,
    "HandshakeInfo": ("c_uint c_uint c_uint c_uint uint64 uint64 bool c_uchar[16] c_uchar[16] "
                      "c_uchar[32] c_uchar[32] Parameters"),
    "NoiseInfo": "c_uint bool bool bool c_size c_uchar[32] c_uchar[32]",
    "CipherState": "c_uint c_uint c_uint uint64 uint64 uint64 bool",
    "Address": "c_uchar c_ushort c_uint c_uchar[16]",
    "StunMessage": "Address c_uchar[12] c_ushort c_ushort c_ushort[16] c_uchar bool bool bool",
    "DiscoveryState": "Address Address c_uint uint64 uint64 uint64 uint64 c_uint c_ushort bool",
    "PunchCandidate": "Address c_uint c_uint",
    "PunchState": "PunchCandidate[8] c_uint c_uint c_uint c_uint c_uint uint64 uint64 uint64",
    "ReceiveState": "uint64 " * 5 + "c_uint " * 6,
    "ReceiveChange": "uint64 uint64 uint64 c_uint c_uint",
    "ReceiveBatchChange": "uint64 uint64 uint64 c_uint c_uint",
    "TransmitState": "uint64 " * 5 + "c_uint " * 6,
    "TransmitFrame": "uint64 uint64 c_uint c_uint",
    "TransmitChange": "uint64 uint64 uint64 c_uint c_uint",
    "MessageState": "c_uint " * 5 + "bool bool",
    "AckRange": "uint64 uint64",
    "RttState": "uint64 uint64 uint64 uint64 c_uint bool",
    "SentEvent": "uint64 uint64 uint64 c_uint c_uint c_uint c_uint",
    "SentState": "uint64 " * 4 + "c_uint " * 6,
    "AckChange": "uint64 uint64 uint64 c_uint c_uint c_uint c_uint",
    "CongestionState": "uint64 " * 9 + "c_uint bool bool " + "uint64 " * 5 + "c_double " * 3,
    "DatagramConfig": "c_uint c_uint c_uint c_uint",
    "DatagramChannel": "c_uint c_uchar c_uchar c_ushort bool uint64",
    "DatagramInfo": "c_uint c_uint uint64 uint64 uint64 uint64 bool",
    "DatagramState": "DatagramConfig " + "c_uint " * 5 + "uint64 " * 17 + "bool",
    "DatagramChannelState": "DatagramChannel uint64 uint64 c_uint c_uint c_uint",
}
PROJECTED = {
    "xrudpendpointconfig": ("StaticPrivate Scope PeerPublic ApplicationContext Trust TrustContext Session HandshakeTimeoutUs MemoryLimit MaxPeers MaxHalfOpen HandshakesPerSecond AddressHandshakesPerSecond Listen ConnectivityChecks ConnectivityTimeoutMs AsyncOperations AsyncBytes SendBatch", "EndpointConfig", "EndpointConfig", "Session HandshakeTimeoutUs MemoryLimit MaxPeers MaxHalfOpen HandshakesPerSecond AddressHandshakesPerSecond Listen ConnectivityChecks ConnectivityTimeoutMs AsyncOperations AsyncBytes SendBatch", "SessionConfig uint64 c_size c_uint c_uint c_uint c_uint bool bool c_uint c_uint c_size c_uint"),
    "xrudpoperation": ("Kind Stream Channel Reason Data Size Capacity TimeoutMs DrainTimeoutMs DatagramLifetimeUs StreamConfig ChannelConfig", "Operation", "Operation", "Kind Stream Channel Reason Capacity TimeoutMs DrainTimeoutMs DatagramLifetimeUs StreamConfig ChannelConfig", "c_uint c_uint c_uint c_uint c_size c_uint c_uint uint64 StreamConfig DatagramChannel"),
    "xrudpoperationresult": ("Result Stream Size Data Error Datagram Sequence", "OperationResult", "OperationResult", "Result Stream Size Datagram Sequence HasData HasError ErrorKind ErrorCode", "c_uint c_uint c_size DatagramInfo uint64 bool bool c_uint c_int"),
    "xrudpwireheader": ("Type PayloadSize KeyEpoch ConnectionId PacketNumber", "Header", "WireHeader",
                        "Type PayloadSize KeyEpoch ConnectionHigh ConnectionLow PacketNumber",
                        "c_uint c_ushort c_uint uint64 uint64 uint64"),
    "xrudpwirepacket": ("Header Payload", "Packet", "WirePacket", "Header PayloadOffset", "WireHeader c_size"),
    "xrudpwireframe": ("Type Flags Size Data", "Frame", "WireFrame", "Type Flags Size DataOffset Next",
                       "c_uint c_uchar c_ushort c_size c_size"),
}
BYTE_CONSTANTS = {"XRUDP_STREAM_BYTES", "XRUDP_STREAM_MESSAGES", "XRUDP_STREAM_FIN", "XRUDP_DATAGRAM_SEQUENCED", "XRUDP_DATAGRAM_INDEPENDENT",
                  "XRUDP_DATAGRAM_ORDERED", "XRUDP_DATAGRAM_LATEST"}


def endpoint_contracts(language, source, blocks, fields):
    events = fields["xrudpendpointevents"]
    for index, key in enumerate([*events, "Trust"], 7):
        if (f'@c_pack_field(11,"{key}",{index},"owned_callback")' not in blocks["Endpoint"]
                or f'@c_owned_callback({index},-1,"XL6RudpTrustOwner",0)' not in blocks["Endpoint"]):
            raise ValueError(f"review endpoint callback slot {key}")
    for event in events:
        route = "onClose" if event == "Close" else f"handlers->{event} ? on{event} : NULL"
        if f"events.{event} = {route};" not in source:
            raise ValueError(f"review endpoint delivery {event}")
    for record, view in (("xrudpendpointconfig", "config"), ("xrudpoperation", "op")):
        members = fields[record]
        for key in (members[6:] if view == "config" else [k for k in members if k not in ("Data", "Size")]):
            target = "options" if view == "config" else "request"
            cast = "(xrudpoperationkind)" if key == "Kind" else ""
            if (f"{view}->{key} = defaults.{key};" not in source
                    or f"{target}.{key} = {cast}{view}->{key};" not in source):
                raise ValueError(f"review default and input mapping for {key}")
    for name in ("Endpoint", "Peer", "OperationFuture"):
        policy = "Future" if name == "OperationFuture" else name
        if (f'@policy("xl6Rudp{policy}Policy")' not in language or f".Destroy = drop{policy}," not in source):
            raise ValueError(f"review lifetime of {name}")
    for name in ("PeerView", "EndpointView", "DiscoveryView", "PunchView", "StreamEventView", "EndpointError"):
        if not re.search(rf'class {name} @header\("xlang_xrudp_endpoint.h"\) @lifetime\("callback"\)', language):
            raise ValueError(f"review callback scope of {name}")
    signatures = (
        'extern "xl6RudpEndpointRollback" @header("xlang_xrudp_endpoint.h") @no_raise @nonblocking @c_result("local_drop") func _rollbackEndpoint(Endpoint endpoint)',
        '@c_pack(11,"XL6RudpHandlers",7,7) @c_pack_callback_group(11,"Data",12)',
        '@c_callback_span(13,0,"const unsigned char*","size_t")',
        '@factory(13,0,_rollbackEndpoint) func bind(NetEngine engine, SocketAddress local, EndpointConfig config, Buffer secret, Buffer? scope=null, Buffer? pin=null, Buffer? context=null, EndpointOpen? onOpen=null, EndpointConfirmed? onConfirmed=null, EndpointPeerClose? onPeerClose=null, EndpointClose? onClose=null, EndpointChanged? onChanged=null, EndpointStreamChanged? onStreamChanged=null, NoiseTrust? onTrust=null)',
        '@factory(8,0,_releasePeer) func connect(SocketAddress remote, Buffer pin, Buffer scope, Buffer? context=null)',
        '@c_owned_callback(3,-1,"XL6RudpTrustOwner",0) @c_outputs(-1,7) func discover(',
        '@c_owned_callback(3,-1,"XL6RudpTrustOwner",0) @c_outputs(-1,7) func punch(',
        'func(EndpointView, uint64, DiscoveryView, EndpointError?)',
        'func(EndpointView, uint64, PunchView, EndpointError?)',
        'func(EndpointView, PeerView, StreamEventView)',
        'func(EndpointView, c_uint, EndpointError?)',
        '@factory(4,0,_releaseFuture) func submitAsync(Operation request, bytes data=b"")',
        '@c_outputs(-1,1) func poll() as (c_int, OperationResult)',
        '@c_result("bytes_view") func data() as bytes?',
        '@c_span(0,"void*","size_t") func copyTo(Buffer output) as bool',
        'extern "xl6RudpFutureDrop" @header("xlang_xrudp_future.h") @no_raise @nonblocking '
        '@c_result("local_drop") func _releaseFuture(OperationFuture future)',
        'extern "xrtFutureWaitFor" @no_raise func waitFor(int64 timeoutMs=-1) as c_int',
        'extern "xrtFutureCancel" @no_raise func cancel() as bool',
    )
    admission = (
        "xrtNetEngineCurrent(active.engine)", "xl6ExecutionResourceLeaveV1(&active)",
        "xl6NativeHandleAccessEndV1(&access)", "xl6RudpEndpointRollback(endpoint)",
        "options.StaticPrivate = secret;", "options.Scope = scope;", "options.PeerPublic = pin;",
        "options.ApplicationContext = context;", "options.TrustContext = registration;",
        "options.Trust = handlers->Trust ? onTrust : NULL;",
        "keySize != XRUDP_KEY_SIZE || (scope ? scopeSize != 16 : scopeSize != 0)",
        "(pin ? pinSize != XRUDP_KEY_SIZE : pinSize != 0) || (context ? contextSize != 32 : contextSize != 0)",
        "pinSize != 32 || scopeSize != 16 || (context ? contextSize != 32 : contextSize != 0)",
        "xrudpconnectconfig config = {pin, scope, context};",
        "if (status != XRUDP_OK) { failure = xrtTakeError(); releaseRegistration(registration); }",
        "registration->Owner.Drop(registration->Owner.reference.Data)",
        "h->Trust(key, XRUDP_KEY_SIZE, h->Data)", "if (!result.ok) accepted = false;",
        "#define xl6RudpFutureDrop xrtFutureDestroy",
        "request.Data = data;", "request.Size = size;", "xrtFutureDestroy(raw);",
        "if (state != XFUTURE_RESOLVED) return (int)state;",
        "out->HasData = result->Data != NULL;", "out->ErrorCode = xrtErrorCode(result->Error);",
        "if (!result || !result->Data) return (xbytesview){0};",
        "if (!view.Data || view.Size > capacity) return false;",
        "if (view.Size) memcpy(data, view.Data, view.Size);",
    )
    if (any(item not in language for item in signatures) or any(item not in source for item in admission)
            or language.count('@c_array_group(1,0,1,"size_t",1) @c_array_input(1,0,"const xnetaddr*","value")') != 4
            or source.count("job->Callback(e, id, state, error, job->User);") != 2
            or source.count("job->Owner.Drop(job->Owner.reference.Data)") != 2
            or source.count("if (status != XRUDP_OK) { (void)owner->Drop(owner->reference.Data); xrtFree(job); }") != 2
            or source.count("releaseRegistration(registration);") != 2
            or source.count("XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF") != 3):
        raise ValueError("review endpoint admission, release and future result lifetime")


def language_mapping(table, manifest):
    artifact = manifest["artifact"]
    if (artifact["xlSources"] != ["src/wire.xl", "src/datagram.xl", "src/recovery.xl", "src/stream.xl", "src/address.xl",
                                      "src/cipher.xl", "src/noise.xl", "src/handshake.xl", "src/session.xl",
                                      "src/endpoint.xl", "src/future.xl"]
            or artifact["cSources"] != ["native/xrudp.c", "native/wire.c", "native/datagram.c", "native/recovery.c", "native/stream.c", "native/address.c",
                                         "native/cipher.c", "native/noise.c", "native/handshake.c", "native/session.c",
                                         "native/endpoint.c", "native/future.c"]
            or artifact["xrtModules"] != ["XRT_MODULE_CORE", "XRT_MODULE_CRC32", "XRT_MODULE_RANDOM_SECURE",
                                          "XRT_MODULE_CRYPTO_CHACHA20_POLY1305", "XRT_MODULE_CRYPTO_HMAC_SHA256",
                                          "XRT_MODULE_CRYPTO_X25519", "XRT_MODULE_CRYPTO_HKDF_SHA256",
                                          "XRT_MODULE_NET_UDP", "XRT_MODULE_ATOMIC", "XRT_MODULE_TIME",
                                          "XRT_MODULE_FUTURE", "XRT_MODULE_MUTEX", "XRT_MODULE_VALUE_CONTAINER"]
            or artifact.get("runtimeSymbols") != ["xl6ExecutionResourceEnterV1", "xl6ExecutionResourceLeaveV1",
                                                   "xl6NativeHandleAccessBeginV1", "xl6NativeHandleAccessEndV1",
                                                   "xl6NetEngineHandlePolicyV1Get", "xl6ErrorScopeBegin", "xl6ErrorScopeEnd",
                                                   "xl6CallbackFailureRecordV1"]
            or artifact["includeDirs"] != ["include"]):
        raise ValueError("unexpected XRUDP module selection")
    language = "\n".join((PACKAGE / name).read_text(encoding="utf8") for name in artifact["xlSources"])
    native = "\n".join((PACKAGE / name).read_text(encoding="utf8") for name in
                       (*artifact["cSources"], "include/xlang_xrudp_wire.h", "include/xlang_xrudp_datagram.h",
                        "include/xlang_xrudp_recovery.h", "include/xlang_xrudp_stream.h", "include/xlang_xrudp_address.h",
                        "include/xlang_xrudp_cipher.h", "include/xlang_xrudp_noise.h", "include/xlang_xrudp_handshake.h",
                        "include/xlang_xrudp_session.h", "include/xlang_xrudp_endpoint.h", "include/xlang_xrudp_future.h"))
    source = " ".join(native.split())
    constants = {}
    expected = selected(table["macros"]) | selected(table["enumerators"])
    inherited = {
    "XFUTURE_PENDING": "0",
    "XFUTURE_RESOLVED": "1",
    "XFUTURE_FAILED": "2",
    "XFUTURE_CANCELLED": "3",
    "XFUTURE_CLOSED": "4",
    "XWAIT_ERROR": "-1",
    "XWAIT_OK": "0",
    "XWAIT_TIMEOUT": "1",
    "XWAIT_CANCELLED": "2",
    "XWAIT_CLOSED": "3",
    }
    for kind, key, value in re.findall(r"^export const (\w+) (\w+) = (-?\d+)$", language, re.M):
        if key in inherited:
            if value != inherited.pop(key) or kind != "c_int":
                raise ValueError(f"wrong Future constant {key}")
            constants[key] = int(value)
            continue
        if key not in expected or key in constants:
            raise ValueError(f"unexpected or duplicate constant {key}")
        required = ("c_int" if expected[key][0].get("owner") == "xrudpresult" else
                    "c_ushort" if key.startswith("XRUDP_STUN_BINDING_") else
                    "c_uchar" if key in BYTE_CONSTANTS else
                    "uint64" if key in ("XRUDP_DATAGRAM_LIFETIME_MAX_US", "XRUDP_INITIAL_RTT_US",
                                         "XRUDP_TIMER_GRANULARITY_US", "XRUDP_PUNCH_INTERVAL_US",
                                         "XRUDP_KEY_PACKETS_MAX", "XRUDP_COOKIE_MAX_AGE_US",
                                         "XRUDP_HANDSHAKE_DEFAULT_TIMEOUT_US", "XRUDP_HANDSHAKE_MAX_TIMEOUT_US") else "c_uint")
        if kind != required:
            raise ValueError(f"wrong type for {key}")
        constants[key] = int(value)
    if inherited or {k for k in constants if k.startswith("XRUDP_")} != set(expected):
        raise ValueError("incomplete XRUDP constants")

    def record(native_name, public, names, types):
        block, = re.findall(rf'^export extern "{native_name}" struct {public} .*?\n(.*?)^end$', language, re.S | re.M)
        if [row.split() for row in block.splitlines()] != [[t, k] for t, k in zip(types.split(), names, strict=True)]:
            raise ValueError(f"review XRUDP record {public}")

    fields = {key: list(field_names(row[0].get("fieldDeclarations", [])))
              for key, row in selected(table["records"]).items()}
    for public, kinds in DIRECT_RECORDS.items():
        name = "xrudp" + (public.removesuffix("State") if public in ("CongestionState", "RttState") else public).lower()
        record(name, public, fields[name], kinds)
    for key, (original, alias, public, names, kinds) in PROJECTED.items():
        if fields[key] != original.split():
            raise ValueError(f"review XRUDP projection {key}")
        record("XL6Rudp" + alias, public, names.split(), kinds)
    record("xnetaddr", "SocketAddress", ["Family", "Port", "Scope", "Address"], "c_ushort c_ushort c_uint c_uchar[16]")
    events = ["Open", "Confirmed", "PeerClose", "Close", "Changed", "StreamChanged"]
    if (len(fields) != 65
            or fields["xrudpconnectconfig"] != ["PeerPublic", "Scope", "ApplicationContext"]
            or fields["xrudpendpointevents"] != events
            or fields["xrudphandshakeconfig"] != ["StaticPrivate", "LocalPublic", "PeerPublic", "Scope", "ApplicationContext",
                                                "Trust", "TrustContext", "Parameters", "TimeoutUs"]
            or fields["xrudpnoiseconfig"] != ["Role", "StaticPrivate", "PeerPublic", "Prologue", "PrologueSize", "Trust", "TrustContext"]
            or fields["xrudpdiscovery"] != ["State", "_Now", "_SendAt", "_FinishAt", "_Transaction", "_Request", "_Size", "_Offered"]
            or fields["xrudppunch"] != ["State", "_Now", "_SendAt", "_Due", "_Transactions", "_Cursor", "_Offered"]
            or fields["xrudpreceiveframe"] != ["Receive", "Offset", "Data", "Size", "Fin"]
            or fields["xrudpack"] != ["DelayUs", "Count", "Ranges"]
            or fields["xrudpackset"] != ["Count", "LargestAtUs", "Ranges"] or fields["xrudpreplay"] != ["Largest", "Bits"]
            or fields["xrudpdatagramview"] != ["Info", "Data"]
            or set(selected(table["callbacks"])) != {"xrudpnoisetrustproc", "xrudpsessionsendproc", "xrudppathsendproc",
                                                       "xrudpdiscoveryproc", "xrudppunchproc"}
            or set(selected(table["callbackFields"])) != {"xrudpendpointevents." + event for event in events}):
        raise ValueError("unexpected XRUDP types")

    blocks = dict(re.findall(r'^export (?:extern "\w+\*" )?class (\w+).*?\n(.*?)^end$', language, re.M | re.S))
    mapping = {}
    drops = {
        "EndpointDestroy": ("dropEndpoint", "_releaseEndpoint(Endpoint endpoint)"),
        "PeerDestroy": ("dropPeer", "_releasePeer(Peer peer)"),
        "SessionDestroy": ("xl6RudpSessionDrop", "_dropSession(Session session)"),
        "HandshakeDestroy": ("xl6RudpHandshakeDrop", "_dropHandshake(Handshake slot)"),
        "NoiseDestroy": ("dropNoise", "_destroyNoise(Noise owner)"),
        "CipherDestroy": ("xl6RudpCipherDrop", "_destroyCipher(Cipher cipher)"),
        "DatagramDestroy": ("dropDatagrams", "_destroyDatagrams(Datagrams pool)"),
        "SentDestroy": ("dropWindow", "_destroySentWindow(SentWindow window)"),
        "ReceiveDestroy": ("dropReceive", "_destroyReceive(Receive stream)"),
        "TransmitDestroy": ("dropTransmit", "_destroyTransmit(Transmit stream)"),
        "MessageDestroy": ("dropMessage", "_destroyMessage(Message stream)"),
    }
    for suffix, (public, target, args) in OPERATIONS.items():
        name = "xrtRudp" + suffix
        owner, method = public.split(".")
        call = rf'extern "{target}" .*? func {method}\('
        if suffix in drops:
            rollback = drops[suffix][1]
            if f'extern "{target}"' not in language or f'@c_result("local_drop") func {rollback}' not in language:
                raise ValueError("missing native rollback")
            call = rf'extern "xl6ForeignViewCloseV1" .*?@c_control\(0\).*? func {method}\('
        rows = [line for line in blocks[owner].splitlines() if re.search(call, line)]
        spans = suffix in {"PacketEncode", "PacketDecode", "FrameNext", "FrameAppend", "FramesValidate",
                           "DatagramInput", "DatagramWrite", "AckDecode", "ReceivePush", "ReceiveCheck",
                           "TransmitWrite", "TransmitMessageWrite", "MessagePush", "StunDecode", "DiscoveryInput",
                           "CipherSeal", "CipherInspect", "CipherOpen", "CookieVerify", "NoiseWrite", "NoiseRead",
                           "ParametersDecode", "HandshakeRetry", "HandshakeAccept", "HandshakeInput",
                           "SessionPathInput", "SessionInput", "SessionWrite", "SessionStreamWrite",
                           "SessionMessageWrite", "SessionDatagramWrite", "PeerWrite", "PeerStreamWrite",
                           "PeerMessageWrite", "PeerDatagramWrite", "PeerSubmitAsync"}
        if not rows or len(rows) != 1 + int(spans):
            raise ValueError(f"missing or duplicate declaration for {name}")
        if spans and ("bytes " not in rows[0] or rows[0].replace("bytes ", "Buffer ").replace(' data=b""', ' data') != rows[1]
                      or '"const void*","size_t"' not in rows[0]):
            raise ValueError(f"review bytes and Buffer overloads for {name}")
        if args:
            function = drops[suffix][0] if suffix in drops else target
            body, = re.findall(rf'\b{function}\([^;{{}}]*\)\s*{{(.*?)^}}', native, re.M | re.S)
            if f"{name}({args})" not in " ".join(body.split()):
                raise ValueError(f"unexpected call to {name}")
        mapping[name] = public
    for owner in ("Peer", "Endpoint"):
        methods = [line for line in blocks[owner].splitlines() if line.startswith('    extern "') and ' func release(' not in line]
        if blocks.get(owner + "View", "").splitlines() != ["    native point handle", *methods]:
            raise ValueError("review endpoint callback surface")
        for name, public in mapping.items():
            if public.startswith(owner + ".") and public.split(".")[1] not in ("configInit", "release", "bind"):
                mapping[name] += " / " + public.replace(owner + ".", owner + "View.")
    if mapping.keys() != selected(table["functions"]).keys() or mapping.keys() != table["functions"].keys():
        raise ValueError("review the XRUDP API surface")
    endpoint_contracts(language, source, blocks, fields)
    frame = ('@c_array_group(0,0,4,"size_t",4) @c_array_record(0,"xrudpreceiveframe") '
             '@c_array_field(0,"Receive",0,"view_raw") @c_array_field(0,"Offset",1,"value") '
             '@c_array_span_field(0,"Data","Size",2,"const void*","size_t") @c_array_field(0,"Fin",3,"value") '
             '@c_outputs(-1,3) func ')
    columns = ('(array<Receive> receivers, array<uint64> offsets, array<bytes> payloads, array<bool> fins, '
               'int count, uint64 remainingCredit) as (c_int, ReceiveBatchChange)')
    contracts = (
        'export extern "const xbytesview*" class SessionPacket @header("xlang_xrudp_session.h") '
        '@lifetime("callback")',
        'extern "xl6RudpPacketSize" @no_raise func size() as c_size',
        'extern "xl6RudpPacketCopy" @no_raise @c_result("bytes_view") func copy() as bytes',
        'extern "xl6RudpPacketCopyTo" @no_raise @c_span(0,"void*","size_t") func copyTo(Buffer output) as bool',
        'export extern "const xrudpaddress*" class SessionDestination @header("xlang_xrudp_session.h") '
        '@lifetime("callback")',
        'extern "xl6RudpDestinationCopy" @no_raise @c_output(1) func copy() as Address',
        'export typedef SessionSend = func(SessionPacket) as c_int',
        'export typedef PathSend = func(SessionPacket, SessionDestination) as c_int',
        'export extern "XL6RudpSession*" class Session @header("xlang_xrudp_session.h") @lifetime("owned") '
        '@policy("xl6RudpSessionPolicy") @scope("XL6RudpNoiseScope")',
        'static extern "xl6RudpSessionAllocate" @no_raise @c_owned_callback(0,-1,"XL6RudpSendOwner",10) '
        '@c_callback_span(0,0,"const void*","size_t") @c_result("owned_view") @factory(3,0,_dropSession) func '
        'allocate(SessionSend send) as Session',
        'extern "xl6RudpSessionCreate" @no_raise @c_ref(0) func open(SessionConfig config, Cipher cipher, uint64 '
        'nowUs) as c_uint',
        'extern "xl6RudpSessionEnablePaths" @no_raise @c_ref(0) @c_owned_callback(1,-1,"XL6RudpSendOwner",10) '
        '@c_callback_span(1,0,"const void*","size_t") func enablePaths(Address verified, PathSend send) as c_uint',
        'extern "xl6RudpSessionPathInput" @no_raise @c_ref(0) @c_span(1,"const void*","size_t") func '
        'pathInput(Address source, bytes packet, uint64 nowUs) as c_uint',
        'extern "xl6RudpSessionPathInput" @no_raise @c_ref(0) @c_span(1,"const void*","size_t") func '
        'pathInput(Address source, Buffer packet, uint64 nowUs) as c_uint',
        'extern "xl6RudpSessionStreamOpen" @no_raise @c_ref(0) @c_outputs(-1,2) func streamOpen(StreamConfig '
        'config) as (c_int, c_uint)',
        'extern "xl6RudpSessionDatagramWrite" @no_raise @c_span(1,"const void*","size_t") @c_outputs(-1,6) func '
        'datagramWrite(c_uint channel, bytes data, uint64 nowUs, uint64 deadlineUs) as (c_int, uint64)',
        'extern "xl6RudpSessionDatagramWrite" @no_raise @c_span(1,"const void*","size_t") @c_outputs(-1,6) func '
        'datagramWrite(c_uint channel, Buffer data, uint64 nowUs, uint64 deadlineUs) as (c_int, uint64)',
        'extern "xl6RudpSessionPoll" @no_raise @c_outputs(-1,2) func poll(uint64 nowUs) as (c_int, uint64)',
        'export extern "XL6RudpHandshake*" class Handshake @header("xlang_xrudp_handshake.h") @lifetime("owned") '
        '@policy("xl6RudpHandshakePolicy") @scope("XL6RudpNoiseScope")',
        'static extern "xl6RudpHandshakeAllocate" @no_raise @c_owned_callback(0,-1,"XL6RudpTrustOwner",0) '
        '@c_callback_span(0,0,"const unsigned char*","size_t") @c_result("owned_view") @factory(3,0,_dropHandshake) '
        'func allocate(NoiseTrust? trust=null) as Handshake',
        'extern "xl6RudpHandshakeCreate" @no_raise @c_ref(0) @c_span(1,"const void*","size_t") @c_span(2,"const '
        'void*","size_t") func start(HandshakeConfig config, Buffer secret, Buffer pin, uint64 nowUs) as '
        'c_uint',
        'static extern "xl6RudpHandshakeRetry" @no_raise @c_span(0,"const void*","size_t") @c_ref(1) @c_span(2,"const '
        'void*","size_t") @c_ref(3) @c_span(5,"const void*","size_t") @c_span(6,"void*","size_t") @c_outputs(-1,11) '
        'func retry(Buffer key, c_uchar[16] scope, Buffer localPublic, Address source, uint64 nowUs, bytes hello, '
        'Buffer output) as (c_int, c_size)',
        'extern "xl6RudpHandshakeNext" @no_raise @c_span(1,"void*","size_t") @c_outputs(-1,4,5) func next(uint64 '
        'nowUs, Buffer output) as (c_int, c_size, uint64)',
        'extern "xl6RudpHandshakeTakeCipher" @no_raise @c_result("owned_view") @factory(1,0,_destroyCipher) @c_inplace("XL6RudpCipher") func '
        'takeCipher() as Cipher',
        'export extern "const xbytesview*" class NoisePeer @header("xlang_xrudp_noise.h") @lifetime("callback")',
        'export typedef NoiseTrust = func(NoisePeer) as bool',
        'extern "xrtRudpNoiseDestroy" @header("xlang_xrudp_noise.h") @no_raise @nonblocking @c_result("local_drop") '
        'func _destroyNoise(Noise owner)',
        'extern "xl6RudpAuthorizedNoiseDestroy" @header("xlang_xrudp_noise.h") @no_raise @nonblocking '
        '@c_result("local_drop") func _destroyAuthorizedNoise(AuthorizedNoise owner)',
        'static extern "xrtRudpNoiseAllocationSize" @no_raise func allocationSize() as c_size',
        'static extern "xl6RudpNoisePublic" @no_raise @c_span(0,"const void*","size_t") @c_span(1,"void*","size_t") '
        'func publicKey(Buffer secret, Buffer output) as bool',
        'static extern "xl6RudpNoiseCreate" @no_raise @c_span(1,"const void*","size_t") @c_span(2,"const '
        'void*","size_t") @c_span(3,"const void*","size_t") @c_result("owned_view") @factory(7,0,_destroyNoise) func '
        'open(c_uint role, Buffer secret, Buffer pin, bytes prologue) as Noise',
        'static extern "xl6RudpNoiseWithTrust" @no_raise @c_span(1,"const void*","size_t") @c_span(2,"const '
        'void*","size_t") @c_span(3,"const void*","size_t") @c_owned_callback(4,-1,"XL6RudpTrustOwner",0) '
        '@c_callback_span(4,0,"const unsigned char*","size_t") @c_result("owned_view") @factory(10,0,_destroyAuthorizedNoise) '
        'func withTrust(c_uint role, Buffer secret, Buffer pin, bytes prologue, NoiseTrust trust) as '
        'AuthorizedNoise',
        'static extern "xl6RudpNoiseResponder" @no_raise @c_span(0,"const void*","size_t") @c_span(1,"const '
        'void*","size_t") @c_owned_callback(2,-1,"XL6RudpTrustOwner",0) @c_callback_span(2,0,"const unsigned '
        'char*","size_t") @c_result("owned_view") @factory(7,0,_destroyAuthorizedNoise) func responder(Buffer secret, '
        'bytes prologue, NoiseTrust trust) as AuthorizedNoise',
        'export extern "XL6RudpAuthorizedNoise*" class AuthorizedNoise @header("xlang_xrudp_noise.h") '
        '@lifetime("owned") @policy("xl6RudpAuthorizedNoisePolicy") @scope("XL6RudpNoiseScope")',
        '@factory(7,0,_destroyCipher) @c_inplace("XL6RudpCipher") func fromKeys(Buffer sendKey, Buffer receiveKey, c_uchar[16] localId, '
        'c_uchar[16] peerId, uint64 packetLimit=0) as Cipher',
        'func issue(Buffer key, c_uchar[16] scope, c_uchar[32] helloHash, Address address, uint64 nowUs, Buffer output)',
        '@c_const(0) @c_span(0,"const void*","size_t") @c_span(1,"void*","size_t") @c_outputs(-1,5) '
        'func inspect(bytes input, Buffer output)',
        'func sealInPlace(Buffer output, c_size offset, c_size size) as (c_int, c_size)',
        'func openInPlace(Buffer output, c_size offset, c_size size) as (c_int, c_size)',
        'func inspectInPlace(Buffer output, c_size offset, c_size size) as (c_int, c_size)',
        '@factory(0,0,_rollbackDiscovery) @c_inplace("xrudpdiscovery") func open(Address server, uint64 nowUs,',
        '@factory(0,0,_rollbackPunch) @c_inplace("xrudppunch") func open(array<Address> candidates, int count,',
        'extern "xl6RudpDiscoveryNext" @no_raise @c_span(1,"void*","size_t") '
        '@c_outputs(-1,4,5) func next(uint64 nowUs, Buffer output) as (c_int, c_size, uint64)',
        '@c_outputs(-1,4,5,6,7) func next(uint64 nowUs, Buffer output) as (c_int, c_size, Address, c_uint, uint64)',
        'func request(c_uchar[12] transaction, bool fingerprint, Buffer output)',
        'func indication(c_uchar[12] transaction, bool fingerprint, Buffer output)',
        'func response(c_uchar[12] transaction, Address mapped, bool fingerprint, Buffer output)',
        'func error(c_uchar[12] transaction, c_ushort code, array<c_ushort> unknown, int count,',
        '@c_array_group(2,2,1,"size_t",3) @c_array_input(2,0,"const uint16_t*","value")',
        frame + "checkBatch" + columns, frame + "pushBatch" + columns,
        '@factory(2,0,_destroyReceive) func open(c_uint capacity, uint64 initialLimit) as Receive',
        '@factory(2,0,_destroyTransmit) func open(c_uint capacity, uint64 peerLimit) as Transmit',
        '@factory(1,0,_destroyMessage) func open(c_uint maximum) as Message',
        '@c_outputs(-1,4) func peek(uint64 offset, Buffer output) as (c_int, c_size)',
        '@c_outputs(-1,4) func peek(bool probe, Buffer output) as (c_int, TransmitFrame)',
        '@c_outputs(-1,3) func read(Buffer? output) as (c_int, c_size)',
        '@c_outputs(-1,5) func resolve(uint64 offset, c_size size, bool fin, bool acknowledged) as (c_int, TransmitChange)',
        '@factory(0,_rollbackAckSet) @c_inplace("xrudpackset") func open() as AckSet',
        '@factory(0,_rollbackAck) @c_inplace("xrudpack") func open() as Ack',
        '@factory(0,0,_rollbackRtt) @c_inplace("xrudprtt") func open(',
        '@factory(1,0,_freeSentEvents) func allocate(c_size capacity) as SentEvents',
        '@factory(1,0,_destroySentWindow) func open(c_uint capacity=0) as SentWindow',
        '@factory(2,0,_destroySentWindow) func openAfter(c_uint capacity, uint64 retiredThrough) as SentWindow',
        '@factory(0,0,_rollbackCongestion) @c_inplace("xrudpcongestion") func open(',
        '@factory(0,0,_rollbackCongestion) @c_inplace("xrudpcongestion") func openAlgorithm(',
        '@c_outputs(-1,3,4) func checkAcknowledge(Ack ack, uint64 nowUs) as (c_int, c_size, AckChange)',
        '@c_outputs(-1,4,5) func acknowledge(Ack ack, uint64 nowUs, SentEvents batch) as (c_int, c_size, AckChange)',
        '@c_outputs(-1,5) func detectLoss(uint64 lossDelayUs, uint64 ackOnlyAgeUs, uint64 nowUs, SentEvents batch)',
        '@c_outputs(-1,5) func canSend(uint64 nowUs, uint64 smoothedRttUs, c_uint size, c_uint flags)',
        '@c_const(1) func apply(SentEvents batch, uint64 nowUs, bool applicationLimited=false)',
        'func get(c_size index) as SentEvent', 'func append(SentEvent item) as c_int',
        'func state() as RttState', 'func state() as CongestionState',
        '@factory(0,_resetReplay) @c_inplace("xrudpreplay") func open() as Replay',
        '@factory(1,0,_destroyDatagrams) func open(DatagramConfig config) as Datagrams',
        '@c_outputs(1,2,3) @c_status(1) @c_output_view(3,"bytes") func peekSend() as (c_int, DatagramInfo, bytes)',
        '@c_outputs(-1,1) func peekSendInfo() as (c_int, DatagramInfo)',
        '@c_outputs(-1,4) func read(Buffer? output, uint64 nowUs) as (c_int, DatagramInfo)',
        '@c_output(3,1) @c_output_view(3,"bytes") func slice(bytes input, c_size offset, c_size size) as bytes',
        '@c_outputs(-1,2) func packetEncodeInPlace(Buffer output, WireHeader header, c_size payloadOffset=0)',
        '@c_outputs(-1,2) func frameAppendInPlace(Buffer output, c_uint kind, c_uchar flags, c_size start, c_size size, c_size offset=0)',
        '@c_const(0) func largest() as uint64', '@c_output(2,1) func word(c_size index) as uint64',
    )
    projections = (
        ".Destroy = dropCipher, .DestroyUnadopted = dropCipher",
        "xl6RudpCipherDrop(raw); xrtFree(raw);",
        "if (slot->Native || !xl6RudpCipherLive(cipher)) return XRUDP_ARGUMENT;",
        "if (status == XRUDP_OK) cipher->Native = NULL; return status;",
        "if (cipher->Native) return true; xrtSetErrorKind(XERR_STATE); return false;",
        "if (xl6RudpCipherLive(cipher)) xrtRudpCipherRetirePrevious(cipher->Native);",
        "if (!output || capacity < packet->Size) return false; memcpy(output, packet->Data, packet->Size);",
        "slot->InSend = true; int status = slot->Send(data, size, slot->User); slot->InSend = false;",
        "slot->InSend = true; int status = slot->PathSend(data, size, destination, slot->PathUser); slot->InSend "
        "= false;",
        "return visit(slot->Owner.reference, context) && (!slot->PathSend || visit(slot->PathOwner.reference, "
        "context));",
        "if (!((XL6RudpSession*)raw)->InSend) return true; xrtSetErrorKind(XERR_STATE);",
        "xrtRudpSessionDestroy(slot->Native); if (slot->PathSend) "
        "(void)slot->PathOwner.Drop(slot->PathOwner.reference.Data); "
        "(void)slot->Owner.Drop(slot->Owner.reference.Data);",
        "slot->Send = send; slot->User = user; slot->Owner = *callback; *output = slot;",
        "if (status != XRUDP_OK) { (void)callback->Drop(callback->reference.Data); return status; } "
        "slot->PathSend = send; slot->PathUser = user; slot->PathOwner = *callback;",
        ".CallBegin = beginSession, .CallEnd = xl6RudpEndCall, .RequestClose = allowSession, .TraceRaw = "
        "traceSession, .Destroy = dropSession",
        "secret, local, pin, config->Scope, config->BindContext ? config->ApplicationContext : NULL,",
        "owner->Trust.Handler ? xl6RudpAuthorizePeer : NULL, owner->Trust.Handler ? &owner->Trust : NULL,",
        "config->Parameters, config->TimeoutUs", "xl6RudpHandshakeOptions(owner, config, secret, NULL, pin)",
        "if (owner->Native || secretSize != XRUDP_KEY_SIZE || pinSize != XRUDP_KEY_SIZE) return XRUDP_ARGUMENT;",
        "if (keySize != XRUDP_KEY_SIZE || localSize != XRUDP_KEY_SIZE) { *written = 0; return XRUDP_ARGUMENT;",
        "owner->Trust = (XL6RudpTrustRegistration){handler, user, *callback, false}",
        ".TraceRaw = xl6RudpTraceTrust, .Destroy = dropHandshake",
        "xrtRudpHandshakeDestroy(owner->Native); if (owner->Trust.Handler) (void)owner->Trust.Owner.Drop(owner->Trust.Owner.reference.Data);",
        "return !owner->Handler || visit(owner->Owner.reference, context)",
        ".Destroy = dropNoise", ".TraceRaw = xl6RudpTraceTrust, .Destroy = dropAuthorized",
        ".CallBegin = xl6RudpBeginCall, .CallEnd = xl6RudpEndCall, .RequestClose = xl6RudpAllowCall",
        ".flags = XL6_FOREIGN_VIEW_DEFER_ACTIVE_DESTROY",
        "if (!((const XL6RudpTrustRegistration*)raw)->InTrust) return true",
        "if (size != XRUDP_KEY_SIZE) return XRUDP_ARGUMENT;",
        "xrudpnoiseconfig config = { XRUDP_RESPONDER, secret, NULL, prologue, length, NULL, NULL }",
        "config->Trust = xl6RudpAuthorizePeer; config->TrustContext = &owner->Trust;",
        "owner->InTrust = true; bool accepted = owner->Handler(key, XRUDP_KEY_SIZE, owner->User); owner->InTrust = false;",
        "visit(owner->Owner.reference, context)", "if (!callback->Hold(callback->reference.Data))",
        "xrtRudpNoiseDestroy(owner->Native); (void)owner->Trust.Owner.Drop(owner->Trust.Owner.reference.Data); xrtFree(owner);",
        "xrtRudpNoiseCreate(config, &owner->Native); if (result != XRUDP_OK) xl6RudpAuthorizedNoiseDestroy(owner);",
        "size == XRUDP_KEY_SIZE && capacity == XRUDP_KEY_SIZE && xrtX25519Public(secret, output)",
        "size == XRUDP_KEY_SIZE && peer->Size == size && xrtConstTimeEqual(peer->Data, pin, size)",
        ".Destroy = dropCipher", "sendSize != XRUDP_KEY_SIZE || receiveSize != XRUDP_KEY_SIZE",
        "if (keySize != XRUDP_KEY_SIZE) return XRUDP_ARGUMENT",
        "if (currentSize != XRUDP_KEY_SIZE) return XRUDP_ARGUMENT",
        "if (currentSize != XRUDP_KEY_SIZE || previousSize != XRUDP_KEY_SIZE) return XRUDP_ARGUMENT",
        "xrtRudpCookieVerify(current, previous, scope, hash, address, now, age, cookie, size)",
        ".Destroy = dropDiscovery, .DestroyUnadopted = dropDiscovery",
        ".Destroy = dropPunch, .DestroyUnadopted = dropPunch",
        "xrtSecureZero(raw, sizeof(xrudpdiscovery))", "xrtSecureZero(raw, sizeof(xrudppunch))",
        "xrtRudpDiscoveryInit(job, server, now, timeout, fingerprint)",
        "xrtRudpPunchInit(job, candidates, count, now, timeout)",
        ".Destroy = dropReceive", ".Destroy = dropTransmit", ".Destroy = dropMessage",
        "#define xl6RudpAckSetInit xrtRudpAckSetInit", "return set->LargestAtUs", "return ack->DelayUs",
        "getRange(ack->Ranges, ack->Count, index, output)", "getRange(set->Ranges, set->Count, index, output)",
        "index >= count", "*output = ranges[index]", "xrtRudpRttInit(state, initial, delay)",
        ".Destroy = dropWindow", "capacity > (SIZE_MAX - sizeof(XL6RudpSentEvents)) / sizeof(xrudpsentevent)",
        "batch->Count == batch->Capacity ? NULL : batch->Items + batch->Count",
        "if (batch->Count == batch->Capacity) return XRUDP_BACKPRESSURE", "batch->Items[batch->Count++] = *event",
        "index >= batch->Count", "*output = batch->Items[index]", "xrtRudpCongestionInit(state, maximum)",
        "xrtRudpCongestionInitAlgorithm(state, maximum, (xrudpcongestionalgorithm)algorithm)",
        "if (result == XRUDP_OK || result == XRUDP_TIMEOUT) *output = due",
        "#define xl6RudpReplayInit xrtRudpReplayInit", "#define xl6RudpReplayReset xrtRudpReplayInit",
        ".Destroy = dropReplay, .DestroyUnadopted = dropReplay", ".Destroy = dropDatagrams",
        "index >= XRUDP_REPLAY_WORDS", "*output = window->Bits[index]", "return window->Largest",
        "h->Type, h->PayloadSize, h->KeyEpoch, readWord(h->ConnectionId), readWord(h->ConnectionId + 8), h->PacketNumber",
        "writeWord(h.ConnectionId, header->ConnectionHigh)", "writeWord(h.ConnectionId + 8, header->ConnectionLow)",
        "packet.Payload - (const unsigned char*)input", "frame.Data - (const unsigned char*)input",
        "output->Next = offset", "offset > input.Size || size > input.Size - offset",
        "offset > capacity || header->PayloadSize > capacity - offset", "start > capacity || size > capacity - start",
        "*output = (xbytesview){view.Data, view.Info.Size}", "if (result == XRUDP_OK) *sequence = value",
    )
    if (any(language.count(item) != 1 for item in contracts) or any(item not in source for item in projections)
            or source.count("xrtRudpDatagramPeekSend(pool, &view)") != 2 or source.count("*info = view.Info") != 2):
        raise ValueError("review lifetime, range or output projection")
    if (source.count("batch->Count += *count;") != 4 or source.count("*output = *state;") != 2
            or source.count(".Destroy = freeRecord, .DestroyUnadopted = freeRecord") != 4
            or language.count("func get(c_size index) as AckRange") != 2):
        raise ValueError("review event accounting and recovery record storage")
    if language.count('@c_array_group(1,0,1,"size_t",1) @c_array_input(1,0,"const xrudpaddress*","value")') != 2:
        raise ValueError("review the punch candidate projection")
    record("XL6RudpHandshakeConfig", "HandshakeConfig",
           "Scope ApplicationContext BindContext Parameters TimeoutUs".split(),
           "c_uchar[16] c_uchar[32] bool Parameters uint64")
    if (source.count(".CallBegin = xl6RudpBeginCall, .CallEnd = xl6RudpEndCall, .RequestClose = xl6RudpAllowCall") != 2
            or source.count(".flags = XL6_FOREIGN_VIEW_DEFER_ACTIVE_DESTROY") != 3
            or source.count("if (!callback->Hold(callback->reference.Data))") != 4):
        raise ValueError("review trust callback registration and reentry")
    if (source.count("if (!xl6RudpCipherLive(cipher)) return XRUDP_ARGUMENT;") != 8
            or source.count("output->Native = NULL;") != 4
            or source.count("slot->InSend = false; return (xrudpresult)status;") != 2):
        raise ValueError("review session callbacks and exclusive Cipher transfer")
    for trusted in (False, True):
        method = "acceptByTrust" if trusted else "accept"
        for rotate in (False, True):
            target = "xl6RudpHandshakeAccept" + ("ByTrust" if trusted else "") + ("Rotating" if rotate else "")
            lines = [row for row in blocks["Handshake"].splitlines() if f'extern "{target}"' in row]
            keys = ["secret", "localPublic"] + ([] if trusted else ["pin"]) + ["key"] + (["previous"] if rotate else [])
            params = ", ".join("Buffer " + key for key in keys)
            expected = [f"func {method}(HandshakeConfig config, {params}, Address source, uint64 nowUs, {kind} packet) as c_uint"
                        for kind in ("bytes", "Buffer")]
            if len(lines) != 2 or any(not row.endswith(suffix) for row, suffix in zip(lines, expected)):
                raise ValueError("review handshake keys and packet")
            body, = re.findall(rf'\b{target}\([^;{{}}]*\)\s*{{(.*?)^}}', native, re.M | re.S)
            body = " ".join(body.split())
            checks = " || ".join(key + "Size != XRUDP_KEY_SIZE" for key in keys)
            previous = "previous" if rotate else "NULL"
            pin = "NULL" if trusted else "pin"
            if (f"if (owner->Native || {checks}) return XRUDP_ARGUMENT;" not in body
                    or f"xl6RudpHandshakeOptions(owner, config, secret, localPublic, {pin})" not in body
                    or f"xrtRudpHandshakeAccept(&native, key, {previous}, source, now, packet, size, &owner->Native)" not in body):
                raise ValueError("review handshake key sizes and optional fields")
    mapping["xrtRudpHandshakeAccept"] += " / Handshake.acceptByTrust"
    for suffix in ("Info", "Write", "Read", "PeerParameters", "CreateCipher", "Destroy"):
        public, target, args = OPERATIONS["Noise" + suffix]
        method = public.split(".")[1]
        if suffix != "Destroy":
            wrapper = "xl6RudpAuthorizedNoise" + suffix
            rows = [row for row in blocks["Noise"].splitlines() if f'extern "{target}"' in row]
            projected = [row for row in blocks["AuthorizedNoise"].splitlines() if f'extern "{wrapper}"' in row]
            if not rows or projected != [row.replace(target, wrapper) for row in rows]:
                raise ValueError(f"review authorized Noise {method}")
            arguments = "noise, input, size" if suffix == "Read" else args
            body, = re.findall(rf'\b{wrapper}\([^;{{}}]*\)\s*{{(.*?)^}}', native, re.M | re.S)
            if "xrtRudpNoise" + suffix + "(" + arguments.replace("noise,", "noise->Native,") + ")" not in " ".join(body.split()):
                raise ValueError(f"review authorization projection for {method}")
        mapping["xrtRudpNoise" + suffix] += " / AuthorizedNoise." + method
    mapping["xrtRudpNoiseCreate"] += " / Noise.withTrust / Noise.responder"
    if (source.count("size != XRUDP_KEY_SIZE || pinSize != XRUDP_KEY_SIZE") != 2
            or source.count("xrudpnoiseconfig config = { (xrudprole)role, secret, pin, prologue, length, NULL, NULL }") != 2
            or source.count("return withTrust(&config, handler, user, callback, output)") != 2
            or language.count('@factory(4,0,_destroyCipher) @c_inplace("XL6RudpCipher") func createCipher(c_uchar[16] localId, c_uchar[16] peerId, uint64 packetLimit=0) as Cipher') != 2
            or 'extern "xl6ForeignViewCloseV1" @no_raise @c_control(0) @c_result("bool_status") func close()' not in blocks["AuthorizedNoise"]):
        raise ValueError("review Noise registration and transfer")
    rotating = [line for line in blocks["Cookie"].splitlines() if 'extern "xl6RudpCookieVerifyRotating"' in line]
    if (len(rotating) != 2 or "func verify(Buffer currentKey, Buffer previousKey," not in rotating[0]
            or "bytes cookie" not in rotating[0] or rotating[0].replace("bytes cookie", "Buffer cookie") != rotating[1]):
        raise ValueError("review previous-key and cookie projections")
    for method in ("Seal", "Open", "Inspect"):
        name = "xrtRudpCipher" + method
        body, = re.findall(rf'\bxl6RudpCipher{method}InPlace\([^;{{}}]*\)\s*{{(.*?)^}}', native, re.M | re.S)
        if ("!output || offset > capacity || size > capacity - offset" not in body
                or f"{name}(cipher->Native, (const unsigned char*)output + offset, size, output, capacity, written)" not in body):
            raise ValueError("review cipher overlap and range guards")
        mapping[name] += " / " + mapping[name] + "InPlace"
    mapping["xrtRudpDiscoveryInit"] += " / Discovery.open"
    mapping["xrtRudpPunchInit"] += " / Punch.open"
    mapping["xrtRudpAckSetInit"] += " / AckSet.open"
    mapping["xrtRudpRttInit"] += " / Rtt.open"
    mapping["xrtRudpCongestionInit"] += " / Congestion.open"
    mapping["xrtRudpCongestionInitAlgorithm"] += " / Congestion.openAlgorithm"
    mapping["xrtRudpReplayInit"] += " / Replay.open"
    mapping["xrtRudpPacketEncode"] += " / Wire.packetEncodeInPlace"
    mapping["xrtRudpFrameAppend"] += " / Wire.frameAppendInPlace"
    mapping["xrtRudpDatagramPeekSend"] += " / Datagrams.peekSendInfo"
    return mapping, constants, fields


def audit(xrt, sdk, out):
    out.mkdir(parents=True)
    table = lock_inputs(xrt, out)
    env = dict(os.environ)
    flags = ["gcc", "-std=gnu11", "-O2", "-Wall", "-Wextra", "-Werror", "-I", sdk, "-I", PACKAGE / "include"]
    manifest = json.loads((PACKAGE / "xlang.package.json").read_bytes())
    mapping, constants, fields = language_mapping(table, manifest)
    single = (PACKAGE / "vendor/xrudp.h").read_text(encoding="utf8")
    # The feature table normally precedes declarations in an upstream build.
    modules = sorted(set(re.findall(r"^#define (XRT_MODULE_\w+)", single, re.M)))
    full = out / "full.c"
    write_text(full, "".join("#define " + key + "\n" for key in modules) +
               '#include <xrt.h>\n#define XRUDP_MODULE_ALL\n#define XRUDP_IMPLEMENTATION\n#include "../vendor/xrudp.h"\n')
    probe = out / "abi.c"
    write_text(probe, declaration_probe(table, constants, include='#include "full.c"', api="XRUDP_API"))
    with probe.open("a", encoding="utf8", newline="\n") as f:
        f.write("TYPE(uint32_t, unsigned int); TYPE(uint16_t, unsigned short); TYPE(uint8_t, unsigned char);\n")
        f.write("TYPE(xrudphandshakephase, unsigned int); TYPE(xrudprole, unsigned int); TYPE(xrudpresult, unsigned int); TYPE(xrudppackettype, unsigned int); TYPE(xrudpframetype, unsigned int);\n")
        f.write("TYPE(xrudpcongestionalgorithm, unsigned int); TYPE(xrudpsenteventkind, unsigned int);\n")
        f.write("TYPE(xrudpendpointstate, unsigned int); TYPE(xrudppeerstate, unsigned int); TYPE(xrudpoperationkind, unsigned int);\n")
    run([*flags, "-fsyntax-only", probe], out, env)
    catalog = set(re.findall(r"^XL6_HOST_XRT_SYMBOL\((\w+)\)$", HOST.read_text(encoding="utf8"), re.M))

    # The full amalgamation gives a few helpers external linkage. Review
    # these against the locked internal declarations, never as public API.
    internal = single.split("/* internal: extlibs/xrudp/src/internal/", 1)[1].split("/* source:", 1)[0]
    private = set(re.findall(r"^\w+\*?\s+(xrudp__\w+)\s*\(", internal, re.M))
    if len(private) != 14 or private.intersection(table["functions"]):
        raise ValueError("review the internal xrudp declarations")

    def compile_object(source, obj, options, expected, helpers=frozenset()):
        run([*flags, *options, "-c", source, "-o", obj], out, env, timeout=240)
        symbols = run(["nm", "-g", "--defined-only", obj], out, env)
        public = set(re.findall(r"^\w+\s+T\s+(\S+)$", symbols, re.M))
        if delta := public ^ (expected | helpers):
            raise ValueError(f"unexpected exports in {obj.name}: {sorted(delta)}")
        imports = xrt_imports(obj, out, env)
        return dict(exports=sorted(public - helpers), internal=sorted(helpers), resident=sorted(catalog.intersection(imports)),
                    missing=sorted(set(imports) - catalog), objectSha256=sha256(obj))

    complete = compile_object(full, out / "full.o", [], table["functions"].keys(), private)
    options = ["-D" + key for key in manifest["artifact"]["xrtModules"]]
    helpers = {"xrudp__transmit_describe", "xrudp__transmit_copy", "xrudp__noise_create",
               "xrudp__path_address", "xrudp__path_clear", "xrudp__path_clock", "xrudp__path_credit",
               "xrudp__path_due", "xrudp__path_echo", "xrudp__path_equal", "xrudp__path_fail",
               "xrudp__path_inspect", "xrudp__path_promote", "xrudp__path_start"}
    if not helpers <= private:
        raise ValueError("review the internal XRUDP stream, Noise and path symbols")
    candidate = compile_object(PACKAGE / "native/xrudp.c", out / "codec.o", options, mapping.keys(), helpers)
    expected = [
        "xrtAtomic32CompareExchange", "xrtAtomic32FetchAdd", "xrtAtomic32FetchSub", "xrtAtomic32Init",
        "xrtAtomic32Load", "xrtAtomic32Store", "xrtAtomic64FetchAdd", "xrtAtomic64FetchSub",
        "xrtAtomic64Init", "xrtAtomic64Load", "xrtCalloc", "xrtCancelDestroy",
        "xrtCancelRequested", "xrtCancelUnwatch", "xrtCancelWatch", "xrtChaCha20Poly1305Seal",
        "xrtChaCha20Poly1305TryOpen", "xrtConstTimeEqual", "xrtCrc32", "xrtErrorFree",
        "xrtErrorKind", "xrtErrorRef", "xrtFree", "xrtFutureDestroy",
        "xrtGetError", "xrtHkdfSha256", "xrtHmacSha256", "xrtHmacSha256Final",
        "xrtHmacSha256Init", "xrtHmacSha256Update", "xrtMalloc", "xrtMutexInit",
        "xrtMutexLock", "xrtMutexUnit", "xrtMutexUnlock", "xrtNetAddrEqual",
        "xrtNetAddrIsLinkLocal", "xrtNetAddrIsMapped", "xrtNetAddrIsMulticast", "xrtNetAddrIsUnspecified",
        "xrtNetEngineAfter", "xrtNetEngineTimerCancelCurrent", "xrtNetPost", "xrtNetPostInit",
        "xrtNetPostPending", "xrtNetUdpAbort", "xrtNetUdpBind", "xrtNetUdpConfigInit",
        "xrtNetUdpDestroy", "xrtNetUdpError", "xrtNetUdpLocal", "xrtNetUdpSendBatch",
        "xrtNetUdpSendTo", "xrtNetWorkerEngine", "xrtNetWorkerIndex", "xrtNetWorkerIsCurrent",
        "xrtPromiseCancel", "xrtPromiseCancelToken", "xrtPromiseCreate", "xrtPromiseDestroy",
        "xrtPromiseResolveOwned", "xrtSecureRandom", "xrtSecureZero", "xrtSetErrorInfo",
        "xrtSetErrorKind", "xrtSha256", "xrtSha256Final", "xrtSha256Init",
        "xrtSha256Update", "xrtTimer", "xrtX25519Public", "xrtX25519Shared",
    ]
    if candidate["missing"] or candidate["resident"] != expected:
        raise ValueError("unexpected XRUDP host dependencies")
    result = dict(revision=table["revision"], implementationSha256=sha256(PACKAGE / "vendor/xrudp.h"),
                  sdkSha256=sha256(sdk / "xrt.h"), hostSha256=sha256(HOST),
                  inventorySha256=sha256(out / "xrudp.json"), probeSha256=sha256(probe), unitSha256=sha256(full),
                  compiler=run(["gcc", "--version"], out, env).splitlines()[0], coreModules=modules,
                  counts={key: len(table[key]) for key in ("functions", "aliases", "records", "macros",
                                                           "enumerators", "callbacks", "callbackFields")},
                  fields=sum(len(list(field_names(r[0].get("fieldDeclarations", [])))) for r in table["records"].values()),
                  diagnostic=complete, codec=candidate, mapping=mapping, constants=constants, codecFields=fields,
                  mappedCallbacks=sorted(selected(table["callbacks"])),
                  mappedCallbackFields=sorted(selected(table["callbackFields"])),
                  unmapped=sorted(table["functions"].keys() - mapping.keys()))
    write_text(out / "report.json", json.dumps(result, indent=2, sort_keys=True) + "\n")
    return result


def check_installed(package):
    artifact = json.loads((PACKAGE / "xlang.package.json").read_bytes())["artifact"]
    for name in (*artifact["xlSources"], *(p for p in artifact["cSources"] if p != "native/xrudp.c"),
                 *(p.relative_to(PACKAGE) for p in (PACKAGE / "include").glob("*.h")), "vendor/xrudp.h", "vendor/LICENSE",
                 "examples/fixtures/session_pair.xl", "examples/fixtures/loopback.xl",
                 *(p.relative_to(PACKAGE) for p in (PACKAGE / "native").glob("*.inc")),
                 *(f"examples/{name}.xl" for name in EXAMPLES)):
        if sha256(package / name) != sha256(PACKAGE / name):
            raise ValueError(f"restage the native xrudp package before testing {name}")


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
            check_installed(xl.parent / "extlibs/xrudp")
        audit(args.xrt.resolve(), xl.parent / "include", out / "audit")
        verify(xl, out / "runs", args.source, 180, source_root=PACKAGE, peers=("xrudp",),
               contracts=CONTRACTS, examples=EXAMPLES)
    except (ValueError, KeyError, OSError, RuntimeError, subprocess.TimeoutExpired) as error:
        parser.exit(1, f"xrudp verification failed: {error}\n")


if __name__ == "__main__":
    main()
