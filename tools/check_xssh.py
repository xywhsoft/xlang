"""Check XSSH's complete native ABI and run the typed wire, packet and connection contracts with xl."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess

from check_xhttp_client import BINDINGS, verify
from check_xjwt import ROOT, run, sha256
from check_xssh_channels import channels, channels_mapping
from check_xssh_io import channel_io, io_mapping
from check_xssh_kexinit import kex_mapping, kexinit
from check_xssh_messages import message_mapping, messages
from check_xssh_pty import pty, pty_mapping
from check_xssh_rekey import rekey, rekey_mapping
from check_xssh_requests import request_mapping, requests
from check_xssh_hostkey import hostkey, hostkey_mapping
from check_xssh_known_hosts import known_hosts, known_host_mapping
from check_xssh_kex_method import kex_method, method_mapping
from check_xssh_kex_session import kex_session, session_mapping
from check_xssh_kex_exchange import kex_exchange, exchange_mapping
from check_xssh_auth import auth_wire, auth_mapping
from check_xssh_auth_session import auth_session, auth_session_mapping
from check_xssh_forward import forward_wire, forward_mapping
from check_xssh_connection import connection_session, connection_mapping
from check_xssh_session_core import session_core, session_core_mapping
from check_xssh_transport_tcp import transport_tcp, transport_tcp_mapping
from check_xssh_session_tcp import session_tcp, session_tcp_mapping
from check_xssh_session_reader import session_reader
from check_xssh_client_core import client_core
from check_xssh_client import client, client_mapping, CLIENT_FIELDS
from check_xssh_stream import session_stream, stream_mapping, EVENT_FIELDS
from check_xssh_identity import identity, identity_mapping
from check_xssh_state import state_mapping, transport_state
from check_xssh_transport_core import transport_core, transport_core_mapping
from check_xssh_transport import transport_mapping, transport_messages
from inventory_xrt_extlibs import BASELINE, DEFAULT_OUT, inventory, render
from snapshot_xrt_extlibs import read_blobs
from stage_xjwt_dynamic import write_text, xrt_imports
from xrt_declaration_probe import declaration_probe, field_names


PACKAGE = BINDINGS / "xssh"
HOST = ROOT / "src/runtime/xl6_host_xrt_symbols.h"
CONTRACTS = {
    "rekey_defaults": "xssh rekey 64 bit limits, default policy and copied fields passed",
    "rekey_clock": "xssh rekey timer seconds, policy milliseconds and independent clocks passed",
    "rekey_quota": "xssh rekey final permitted packet and required decision without counter advance passed",
    "rekey_counters": "xssh rekey directional byte and block thresholds and saturating counters passed",
    "rekey_resets": "xssh rekey request, separate direction commits and simultaneous reset passed",
    "rekey_invalid": "xssh rekey invalid policy and timer errors preserve input snapshots passed",
    "rekey_allocations": "xssh rekey policy lifecycle passed without XRT allocations",
    "flow_send": "xssh core send prepare, rollback, commit and stable value snapshots passed",
    "flow_receive": "xssh core short read retry, original payload offset and commit accounting passed",
    "flow_abort": "xssh core abandoned consumed packet closes protocol state without sequence rollback passed",
    "flow_callback": "xssh core callback reentry, short fill rollback and subsequent write passed",
    "flow_threads": "xssh core foreign thread rejection and closed aliases passed",
    "flow_memory": "xssh core factory allocation failures, invalid policy cleanup and stable heap passed",
    "flow_lifecycle": "xssh core bounded paired input, configuration retry and shutdown passed",
    "flow_duplex": "xssh paired core mode activation and workspace payload interoperability passed",
    "flow_budget": "xssh core timer units, explicit request and budget snapshots passed",
    "public_ranges": "xssh public key bounded offsets, opaque tail and all truncated prefixes passed",
    "public_signatures": "xssh generic signature fields, unsupported algorithm and atomic writer passed",
    "public_ed25519": "xssh ed25519 blob format, strict lengths and byte exact encoding passed",
    "public_verify": "xssh RFC 8032 wrapped public vector and verification status propagation passed",
    "public_line": "xssh quoted options, trimmed comment, exact blob and key comparison passed",
    "public_bounds": "xssh key line clipping, altered lengths and invalid field ranges passed",
    "public_fingerprint": "xssh SHA256 digest, capacity before writes and OpenSSH fingerprint terminator passed",
    "public_allocations": "xssh public key parsing, decoding, match and fingerprint without XRT allocations passed",
    "known_fields": "xssh known host marker, workspace key and caller range validation passed",
    "known_patterns": "xssh known host exclusions, nonstandard port and invalid hash projection passed",
    "known_hash": "xssh known host published hash vector, complete token and database match passed",
    "known_hash_limits": "xssh known host hash salt, capacity and unchanged short buffers passed",
    "known_cursor": "xssh known host strict and lenient cursor, absolute text ranges and final comments passed",
    "known_cursor_errors": "xssh known host invalid flags, short replacement source and cursor overflow passed",
    "known_trust": "xssh known host new, changed, CA candidate, matching and revoked precedence passed",
    "known_strict": "xssh known host strict invalid record, unknown marker and error decisions passed",
    "known_allocations": "xssh known host cursor, match and database decision without XRT allocations passed",
    "ecdh_range": "xssh method init absolute offsets, trailing input and short range passed",
    "ecdh_reply": "xssh method reply binary fields, wrong type and all short prefixes passed",
    "ecdh_writer": "xssh method writer capacity, offsets and empty framed fields passed",
    "transcript_bounds": "xssh transcript version validation, exact measurement and atomic packed ranges passed",
    "curve_sizes": "xssh method fixed sizes, output alias rejection and explicit buffer cleaning passed",
    "curve_exchange": "xssh method two locally generated ephemeral pairs and equal exchange digests passed",
    "method_vector": "xssh upstream exchange digest and 40 byte derivation vectors passed",
    "method_sizes": "xssh method digest capacity, session id and label errors preserve output passed",
    "method_allocations": "xssh method messages and transcript packing without XRT allocations passed",
    "state_invalid": "xssh transport state invalid inputs, rule boundaries and independent snapshots passed",
    "state_lifecycle": "xssh transport directional quotas, actions, application gates and snapshot rollback passed",
    "state_ranges": "xssh transport bounded overlapping inputs, selection offsets and retry passed",
    "state_server": "xssh transport server side client ordering and reversed direction rules passed",
    "state_order": "xssh transport extension ordering and dedicated status tracking passed",
    "state_rekey": "xssh subsequent proposal directional gates and preserved strict state passed",
    "state_allocations": "xssh transport state transitions without XRT allocations passed",
    "kex_roles": "xssh kex role defaults, initial lists and native cipher classification passed",
    "kex_custom": "xssh custom kex proposal ten lists, cookie and original range passed",
    "kex_pair": "xssh client order, directional results and peer proposal flags passed",
    "kex_ranges": "xssh paired kex ranges, empty MAC views and feature phase passed",
    "kex_failure": "xssh kex truncated messages, failed writes and unsupported pairs passed",
    "kex_memory": "xssh prebuilt kex proposals and paired reads without XRT allocations passed",
    "kex_secure": "xssh native random cookie, default and custom lists and size rollback passed",
    "transport_controls": "xssh transport tags, empty controls and unsigned sequences passed",
    "transport_fields": "xssh transport message fields, original offsets and binary bytes passed",
    "transport_ranges": "xssh transport truncation, field rollback and invalid service names passed",
    "transport_list": "xssh extension entries, absolute ranges, empty values and all short inputs passed",
    "transport_invalid": "xssh invalid extension names, counts, stale input and out of range cursors passed",
    "transport_arrays": "xssh extension array pairing, explicit limits and write rollback passed",
    "transport_memory": "xssh large extension list, allocation free cursor and repeated writer heap passed",
    "channels_observer": "xssh retained channel observers, replacement, cancellation and clear passed",
    "channels_expiry": "xssh channel and iterator views expire after synchronous use passed",
    "channels_reentry": "xssh channel reentry rejection and iterator cleanup after exceptions passed",
    "channels_ordering": "xssh channel limits, ordered iteration, gaps and absent IDs passed",
    "channels_replies": "xssh per-channel reply expansion, ordered draining and graceful removal passed",
    "channels_incoming": "xssh inbound channel range, acceptance, rejection and independent snapshots passed",
    "channels_allocations": "xssh channels factory, map and reply allocation rollback and stable heap passed",
    "channels_threads": "xssh channel collection thread confinement and stale aliases passed",
    "channels_ownership": "xssh channel observer failed after removal, replacement and stable heap passed",
    "request_fields": "xssh channel request session fields and binary ranges passed",
    "request_process": "xssh channel signal validation and exit status widths passed",
    "request_terminal": "xssh window changes, nonzero boolean and break duration passed",
    "request_errors": "xssh channel requests reject invalid replies, names, tails and overflow passed",
    "request_truncated": "xssh exit notice all short prefixes and writer capacities passed",
    "request_allocations": "xssh channel request reads and writes under zero allocation budget passed",
    "pty_cursor": "xssh terminal mode cursor bounds, nonzero offsets and 321 entries passed",
    "pty_limits": "xssh terminal mode control bytes, short values and writer rollback passed",
    "pty_request": "xssh PTY request fields, all prefixes and malformed input passed",
    "pty_allocations": "xssh PTY and terminal operations under zero allocation budget passed",
    "io_borrow_reuse": "xssh borrow storage reuse, overflow rollback and ordered release passed",
    "io_borrow": "xssh interleaved channel borrows and references survive partial sends and close",
    "io_move": "xssh channel shared budget, zero length, failed take and chain move passed",
    "io_pending": "xssh channel prepare, abort, window exhaustion, resume and shutdown passed",
    "io_callback": "xssh channel inspection scope, reentry, callback failure and retry passed",
    "io_receive": "xssh bounded channel receive, abort, partial reads and clear accounting passed",
    "io_lifetime": "xssh channel pool retention, outstanding close and thread confinement passed",
    "io_opening": "xssh queued open, peer acceptance, rejection and two-sided exchange passed",
    "io_factories": "xssh channel factory failures, partial adoption and final release passed",
    "io_allocations": "xssh send and receive allocation rollback, retry and stable heap passed",
    "message_ranges": "xssh message absolute ranges, exact length and every short prefix passed",
    "message_window": "xssh window credit, typed binary data and writer rollback passed",
    "message_opening": "xssh open extensions, confirmation and UTF-8 failure fields passed",
    "message_fixed": "xssh EOF, close and both reply tags preserve recipients and reject tails",
    "message_requests": "xssh channel and global request types, reply flags and opaque tails passed",
    "message_global_reply": "xssh global success tails and strict single byte failures passed",
    "message_allocations": "xssh prebuilt message views and writes passed without XRT allocations",
    "core_phases": "xssh channel open, rejection, failure snapshots and reset passed",
    "core_credit": "xssh channel recipient checks, send limits and partial window credit passed",
    "core_close": "xssh channel half close, recipient rollback and post-close drain passed",
    "reply_ring": "xssh reply ring, full width tokens and wrapped resize passed",
    "reply_allocations": "xssh reply queue allocation recovery, stable heap and ordered retry passed",
    "reply_lifetime": "xssh reply queue thread confinement and alias invalidation passed",
    "channel_flow": "xssh channel flow control, value copies and credit limits passed",
    "channel_lifetime": "xssh channel half close, in-flight data and close reply passed",
    "codec_auth": "xssh codec authentication, overlap and invalid cursor rollback passed",
    "codec_cipher": "xssh AES-GCM sizes, small buffer, incremental input and independent counters passed",
    "codec_pending": "xssh codec pending writes, abort, offset, plain view and sequence reset passed",
    "codec_reentry": "xssh codec reentry, short padding, disabled tracking and recovery passed",
    "packet_contract": "xssh plain packet golden, byte ranges and sequence passed",
    "packet_callback": "xssh packet callback short fill, exception, expiration and retry passed",
    "packet_limits": "xssh packet length, block, cursor, truncation and disabled sequence passed",
    "packet_random": "xssh packet system padding, concatenation and wraparound passed",
    "packet_pin": "xssh packet output remains pinned through synchronous callback and releases after it",
    "packet_allocations": "xssh packet prebuilt callback and borrowed inputs pass without XRT allocation",
    "wire_contract": "xssh wire fixed widths, network order and empty string passed",
    "wire_bounds": "xssh wire exact capacity, truncated fields and cursor rollback passed",
    "wire_names": "xssh name validation, preference order and partial match rejection passed",
    "wire_banner": "xssh incremental banner, CRLF and 255 byte boundaries passed",
    "wire_mpint": "xssh canonical signed and unsigned mpint boundaries and rollback passed",
    "wire_allocations": "xssh prebuilt wire allocation guard and descriptor array failure recovery passed",
    "wire_cursor": "xssh reader overloads, explicit array lengths and invalid cursor recovery passed",
    "kex_begin": "xssh random KEX start, negotiated ranges and rollback passed",
    "kex_invalid": "xssh KEX idle and invalid calls preserve outputs and report no views passed",
    "kex_abort": "xssh KEX server prepared read abort terminates generation passed",
    "kex_callback": "xssh KEX core argument reentry and callback recovery passed",
    "kex_large": "xssh KEX large transcript allocation failure, retry and release passed",
    "kex_allocations": "xssh KEX compact transcript, short writer and rollback without allocations passed",
    "session_memory": "xssh KEX factory allocation failures, invalid role cleanup and stable heap passed",
    "kex_threads": "xssh KEX session foreign thread rejection and closed aliases passed",
    "kex_duplex": "xssh two endpoint KEX, trust gate, rekey and preserved session id passed",
    "exchange_versions": "xssh exchange version transactions and retained pool passed",
    "exchange_threads": "xssh exchange foreign thread rejection and closed aliases passed",
    "exchange_expiry": "xssh exchange mutable and read only callback views expire passed",
    "exchange_reentry": "xssh exchange reentrant clear blocked, callback recovery and deferred close passed",
    "exchange_memory": "xssh exchange factory allocation failures, invalid role cleanup and stable heap passed",
    "exchange_staging": "xssh exchange staging allocation failure, retry and stable heap passed",
    "exchange_rollback": "xssh exchange KEXINIT staging rollback and safe begin retries passed",
    "exchange_transcript": "xssh exchange transcript capacity, packed proposal ranges and stable generation passed",
    "exchange_duplex": "xssh exchange, rekey, authentication, connection transactions and channel replies passed",
    "reader_state": "xssh reader state, exclusive read path, invalid timers and repeated release passed",
    "reader_version": "xssh reader attachment rejects pending version and preserves incomplete input passed",
    "reader_memory": "xssh reader owner allocation failures, abort and retained bytes passed",
    "reader_threads": "xssh reader foreign thread and closed alias control passed",
    "identity_pem": "xssh OpenSSH PEM size, mutable workspace, container and encryption flag passed",
    "identity_signature": "xssh OpenSSH Ed25519 raw signature, envelope and independent vector passed",
    "identity_invalid": "xssh OpenSSH PEM alias, short destination and invalid decoded container wipe passed",
    "identity_publics": "xssh OpenSSH encrypted metadata, two public entries and cursor end passed",
    "identity_ranges": "xssh OpenSSH cursor bounds, signature capacity and stale view rejection passed",
    "identity_memory": "xssh OpenSSH container and iterator fault injection with no allocation passed",
    "identity_bounds": "xssh OpenSSH every truncated prefix, invalid comment and malformed PEM body passed",
    "client_core_idle": "xssh client core defaults, reader ownership and identification rollback passed",
    "client_core_invalid": "xssh client core invalid config, role, timer and stale operations passed",
    "client_core_limits": "xssh client core output limit, read transaction and repeatable space error passed",
    "client_core_threads": "xssh client core foreign thread and closed alias control passed",
    "client_core_memory": "xssh client core failed attachment retry and pending write teardown passed",
    "client_core_duplex": "xssh client core loopback, deferred host verification, methods retry and two local builders passed",
    "client_wait": "xssh future handoff, outside cancellation, close and alias expiry passed",
    "client_wait_race": "xssh future handoff and discard have a single winner passed",
    "client_wait_oom": "xssh future registration, overflow allocation failure and retry passed",
    "client_attach_race": "xssh client listener close and queued wakes during synchronous attach passed",
    "client_attach_oom": "xssh client listener allocation failure during event ownership transfer passed",
    "client_listen_invalid": "xssh client listener invalid address, timeout and retired engine passed",
    "client_dial_invalid": "xssh dial validation, cancellation, refusal and resolver retirement passed",
    "client_dial_oom": "xssh client dial allocation failure during handoff passed",
    "client_dial_race": "xssh dial fast peer close and callback order passed",
    "client_dial_worker": "xssh client dial rejects same engine waits without blocking passed",
    "client_session": "xssh managed client session requests, terminal, resize and reply tokens passed",
    "client_forward": "xssh managed client synthetic forwarding messages, reply tokens and ranges passed",
    "client_channels": "xssh managed client channel open, data, window, eof and close passed",
    "client_replies": "xssh managed client global replies, incoming accept and deferred rejection passed",
    "client_guards": "xssh client channel operations before ready and suppressed callbacks passed",
    "client_writer": "xssh client builder exact space, callback failure, closure and open context passed",
    "client_start": "xssh client identification, worker, reply budget and wake abort passed",
    "client_invalid": "xssh client invalid arguments, budgets and retired engine passed",
    "client_race": "xssh client deferred close, queued wake ownership and alias expiry passed",
    "client_timeout": "xssh client handshake deadline and close notification passed",
    "client_memory": "xssh client allocation failure and retired engine ownership passed",
    "client_duplex": "xssh managed client held packets, explicit host pin, scoped auth and ready passed",
    "client_reserve": "xssh client reply reservation allocation failure and retry passed",
    "stream_listen": "xssh stream server attach, deferred rejection and single open passed",
    "stream_listen_invalid": "xssh listener invalid address, server role and retired engine passed",
    "stream_cancel": "xssh listener cancellation before accept and quiescent wait passed",
    "stream_accept_race": "xssh listener close and queued wakes during synchronous attach passed",
    "stream_attach_oom": "xssh listener allocation failure during event ownership transfer passed",
    "stream_start": "xssh stream version and abort passed",
    "stream_held": "xssh stream held version and packet, wake, accept and reject passed",
    "stream_race": "xssh stream deferred close, queued wake ownership and alias expiry passed",
    "stream_invalid": "xssh stream address, port, role and retired engine checks passed",
    "stream_stop": "xssh stream stop, worker affinity and repeated completion passed",
    "stream_truncated": "xssh stream truncated identification and EOF passed",
    "stream_memory": "xssh stream allocation failure and retired engine ownership passed",
    "stream_duplex": "xssh stream identification, key exchange, explicit host pin and auth begin passed",
    "session_tcp_idle": "xssh session TCP config, initial state and identification rollback passed",
    "session_tcp_invalid": "xssh TCP session invalid timers, configurations, output ranges and peer versions passed",
    "session_tcp_memory": "xssh TCP session factory allocation failures, invalid role cleanup and stable heap passed",
    "session_tcp_oom": "xssh TCP session input allocation failure and retry passed",
    "session_tcp_ranges": "xssh TCP session split banners, bounded queue, pinned ranges and retry passed",
    "session_tcp_threads": "xssh TCP session foreign thread rejection and closed aliases passed",
    "session_tcp_retry": "xssh TCP session rejected closed stream, retained output and submitted once passed",
    "session_tcp_callback": "xssh TCP session callback guard, short fill rollback and range writers passed",
    "session_tcp_duplex": "xssh TCP session loopback, automatic activation, auth, rekey and channel replies passed",
    "transport_tcp_idle": "xssh TCP config, initial state and identification rollback passed",
    "transport_tcp_ranges": "xssh TCP split banners, bounded queue, pinned ranges and retry passed",
    "transport_tcp_invalid": "xssh TCP invalid timers, configurations, output ranges and peer versions passed",
    "transport_tcp_memory": "xssh transport TCP factory allocation failures, invalid role cleanup and stable heap passed",
    "transport_tcp_threads": "xssh transport TCP foreign thread rejection and closed aliases passed",
    "transport_tcp_retry": "xssh TCP rejected closed stream, retained output and submitted once passed",
    "transport_tcp_callback": "xssh TCP callback guard, short fill rollback and range writers passed",
    "transport_tcp_duplex": "xssh TCP two worker loopback, split header, pending keys and workspace payload passed",
    "session_core_idle": "xssh session core lifecycle, idle operations and terminal state passed",
    "session_core_bounds": "xssh session core range, timer, channel and packet output checks passed",
    "session_core_rollback": "xssh session core combined and split write rollback, overlap and duplicate bind passed",
    "session_core_staged": "xssh session core staged input survives wipe, failed bind and retry passed",
    "session_core_oom": "xssh session core staged payload allocation failure, recovery and fail cleanup passed",
    "session_core_memory": "xssh session core factory allocation failures, invalid role cleanup and stable heap passed",
    "session_core_pool": "xssh session core pool retained after close, version retry and pending cleanup passed",
    "session_core_threads": "xssh session core foreign thread rejection and closed aliases passed",
    "session_core_reentry": "xssh session core reentrant clear blocked, callback recovery and deferred close passed",
    "session_core_expiry": "xssh session core mutable and read only callback views expire passed",
    "session_core_duplex": "xssh session core duplex, automatic activation, rekey and ordered channel replies passed",
    "connection_idle": "xssh connection session idle, missing authentication and idempotent clear passed",
    "connection_ranges": "xssh connection channel identifier and payload range checks passed",
    "connection_memory": "xssh connection session factory allocation failures, invalid role cleanup and stable heap passed",
    "connection_threads": "xssh connection session foreign thread rejection and closed aliases passed",
    "connection_capacity": "xssh connection zero global capacity, overflow and invalid channel settings passed",
    "connection_closed": "xssh connection cleared sessions and closed transport argument checks passed",
    "forward_global": "xssh forward request and cancellation, empty address and absolute offsets passed",
    "forward_reply": "xssh allocated port field, full uint16 range and strict response size passed",
    "forward_channel": "xssh direct and forwarded channel envelope, binary host and source ranges passed",
    "forward_bounds": "xssh forwarding invalid port and capacity rollback for all message writers passed",
    "forward_truncated": "xssh forwarding envelope every short prefix and trailing marker passed",
    "forward_malformed": "xssh forwarding reply flag, invalid wire ports and outside slice passed",
    "forward_heap": "xssh forwarding preallocated envelope operations with allocation denied passed",
    "login_idle": "xssh authentication idle, budget, invalid timer and repeated clear passed",
    "login_fields": "xssh authentication fields inaccessible outside read transaction passed",
    "login_preconditions": "xssh authentication requires a matching established transport passed",
    "login_bounds": "xssh authentication range boundaries and unchanged writer cursor passed",
    "login_memory": "xssh auth session factory allocation failures, invalid role cleanup and stable heap passed",
    "login_threads": "xssh authentication session foreign thread rejection and closed aliases passed",
    "login_closed": "xssh authentication closed transport and session rejection passed",
    "login_buffer": "xssh transport mutable payload, independent offsets and cancellation passed",
    "methods_password": "xssh password field offsets, optional field, all short prefixes and wiping passed",
    "methods_rollback": "xssh password invalid UTF8, empty text, capacity and trailing byte passed",
    "methods_prompt": "xssh shared method number, UTF8 prompt and absolute ranges passed",
    "methods_public": "xssh public key optional and present signature framing and prefixes passed",
    "methods_ok": "xssh public key acknowledgement, malformed blob and short writer passed",
    "methods_host": "xssh host based UTF8, relative input, signature and all short prefixes passed",
    "methods_names": "xssh host name labels and absolute name length limits passed",
    "methods_framing": "xssh public key and host based signing input framing passed",
    "methods_reject": "xssh auth method rejected inputs and transactional writes passed",
    "methods_heap": "xssh preallocated auth method readers and writers with allocation denied passed",
    "auth_request_fields": "xssh auth generic method fields, source offsets and no method request passed",
    "auth_failure": "xssh auth partial success, truncation and exact success framing passed",
    "auth_banner": "xssh auth banner UTF8, short output rollback and all short prefixes passed",
    "auth_keyboard": "xssh auth keyboard request, explicit language and bounded ranges passed",
    "auth_challenge": "xssh auth challenge nonzero base, prompt echo, invalid cursor and prefixes passed",
    "auth_responses": "xssh auth response empty entry, cursor limits and short prefixes passed",
    "auth_arrays": "xssh auth arrays, mismatched counts, empty lists and rollback passed",
    "auth_budget_limits": "xssh auth guard exact boundary, four limits and persistent exhaustion passed",
    "auth_budget_time": "xssh auth guard seconds, millisecond deadline, invalid input and completion passed",
    "auth_allocations": "xssh auth allocation free reader and guard, repeated array writer lifetime passed",
    "auth_large": "xssh auth large array temporary storage, rollback and complete iteration passed",
}
EXAMPLES = {
    "service_packet": "message byte: 5\nservice: ssh-userauth\nempty key fingerprint: SHA256:47DEQpj8HBSa+/TImW+5JCeuQeRkm5NMpJWZG3hSuFU\nxssh example: PASS",
    "rekey_time": "true true",
    "rekey_budget": "1 0\n2 1\n3 1\n3 2",
    "rekey_directions": "128 48\n0 48",
    "rekey_request": "true true false",
    "transport_retry": "true 0\nfalse 0\nfalse 1",
    "transport_read": "16 true 1",
    "transport_policy": "0 1\ntrue",
    "transport_exchange": "true true\nfalse false",
    "hostkey_blob": "51 11 32",
    "hostkey_text": "example\n51 true",
    "hostkey_verify": "true",
    "hostkey_fingerprint": "SHA256:bbXpuKG6zhzdmnxq256TlqzFBzRl2f6OOg722cYNbU8",
    "known_hosts_line": "host.example\n11 true",
    "known_hosts_patterns": "true true\ntrue",
    "known_hosts_cursor": "2 false\n3 true",
    "known_hosts_trust": "true\ntrue 2",
    "known_hosts_hashed": "true false",
    "method_init": "8 5 3",
    "method_reply": "7 6 9",
    "method_transcript": "0 35 42",
    "method_pair": "true",
    "method_digest": "true",
    "state_identification": "false true true\n0",
    "state_rules": "0 1 1",
    "state_prepare": "3 7\n1 true",
    "state_close": "true true",
    "kex_defaults": "ssh-ed25519 none",
    "kex_proposal": "1 16 false",
    "kex_selection": "21 17\n11 4",
    "kex_features": "true true true",
    "transport_extensions": "5 4\n4 2",
    "transport_debug": "true 6 2",
    "transport_service": "5 4\n14 4",
    "transport_disconnect": "11 4 2",
    "transport_sequence": "42 5",
    "channels_open": "1 41 64",
    "channels_accept": "true 42 128",
    "channels_tokens": "72\n23 1",
    "channels_iterate": "0 false\n1 false\n2 false",
    "channels_removed": "removed 0\n0",
    "request_env": "7 true 5 3\n0",
    "request_window": "100 36 900 576\ntrue false",
    "request_exit": "9 12\n4 false 6 2",
    "request_subsystem": "9 true\n4 4",
    "request_break": "3 true 250",
    "pty_modes": "53 1\n128 38400",
    "pty_size": "7 true 5\n80 24 640 480",
    "pty_nested": "6 1 1 3",
    "io_send": "41 4 6\n41 2 2\n58",
    "io_receive_window": "5 0\n5 5\n32",
    "io_inspect": "9 4\n4",
    "io_blocks": "true 0\n0 14",
    "io_pool": "1 true\n0",
    "message_data": "6 9 3\n6",
    "message_open": "7 256 32\n12 16",
    "message_packet": "5 14 3\n65",
    "message_reply": "12 3\n41 0",
    "message_global": "4 true 2\n1",
    "message_failure": "7 4 12 5",
    "core_open": "7 12 16\n84",
    "core_accept": "20 12\n32",
    "core_drain": "true 10\n0",
    "reply_queue": "41 2\n41 1\n12 0",
    "reply_resize": "7 9",
    "channel_window": "8 4\n8 22 2",
    "channel_close": "false true\ntrue",
    "codec_commit": "16 true 0\nfalse 1",
    "codec_roundtrip": "36 1 3",
    "packet_dimensions": "8 12 16",
    "packet_split": "5 3 16",
    "packet_padding": "1 16",
    "name_choice": "blue",
    "banner_retry": "8 12 22",
    "wire_roundtrip": "42 5 3",
    "signed_integer": "2",
    "session_events": "true\ntrue",
    "session_proposal": "17 11 22",
    "session_client": "37 32",
    "session_retry": "37 true",
    "session_server": "32 true",
    "exchange_version": "true",
    "exchange_pool": "true\n0",
    "exchange_record": "19 19 17",
    "exchange_inspect": "true",
    "exchange_prepare": "32",
    "reader_start": "true\ntrue\ntrue",
    "reader_input": "true 3",
    "reader_offer": "true true\n0 true",
    "identity_size": "250\n1 false",
    "identity_list": "51 11",
    "identity_sign": "83 true",
    "client_core_start": "true 14\ntrue true",
    "client_core_config": "2 false true",
    "client_core_offer": "true true\ntrue true true",
    "client_listen_once": "1 true\n1 true",
    "client_dial_local": "1 true\ntrue true",
    "client_dial_cancel": "cancelled 0",
    "client_wait_close": "true true\ntrue true",
    "client_wait_cancel": "true true\ntrue true",
    "client_terminal": "7 7\ntrue 27",
    "client_forward_check": "7 5 1234 4321",
    "client_message": "true 0\ntrue 19",
    "client_open": "true 7 24",
    "client_config": "30000 4096\n5000 8 4",
    "client_banner": "14 true",
    "client_budget": "true 8",
    "stream_server": "1 true",
    "stream_pair": "true true",
    "stream_open": "2 true",
    "stream_version": "12 true",
    "stream_hold": "1 true",
    "session_tcp_actions": "true\n15 true\ntrue",
    "session_tcp_receive": "12 0 true",
    "session_tcp_pair": "true true\ntrue",
    "session_tcp_offer": "true true\n0",
    "transport_tcp_start": "4096 15\n0",
    "transport_tcp_banner": "7 12\n3",
    "transport_tcp_limit": "true 16\n1",
    "transport_tcp_loopback": "0 13\n0",
    "session_core_actions": "read peer version\nwrite proposal",
    "session_core_retry": "0 false\ntrue true",
    "session_core_proposal": "true true\nfalse true",
    "session_core_pair": "true true\ntrue",
    "connection_start": "waiting for authentication",
    "connection_open": "7 16384 4096",
    "connection_tokens": "52 41 42",
    "connection_window": "3840 256\n4096 0",
    "forward_request": "23 4 0",
    "forward_cancel": "32 6 1000",
    "forward_result": "65535",
    "forward_envelope": "7 4096 4 6",
    "login_service": "5 12\n5 12",
    "login_start": "waiting for key exchange",
    "login_payload": "0",
    "login_limit": "true true\ntrue",
    "methods_notice": "12 2",
    "methods_cleanup": "6 false",
    "methods_reply": "4 13 9",
    "methods_identity": "true\nfalse",
    "methods_fields": "4 9 6",
    "auth_notice": "6 5",
    "auth_request": "4 14 4 0",
    "auth_prompts": "6 true\n7 false",
    "auth_choices": "2 4 1",
    "auth_budget": "1 64 true",
}


def lock_inputs(xrt, out):
    lock, index = (json.loads(p.read_bytes()) for p in (BASELINE, DEFAULT_OUT))
    product = lock["products"]["xssh"]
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
    table = dict(product="xssh", revision=revision, header=header, **inventory(blobs[header["path"]].decode("utf8")))
    path = out / "xssh.json"
    path.write_bytes(render(table))
    if sha256(path) != index["products"]["xssh"]["inventorySha256"]:
        raise ValueError("xssh inventory changed")
    return table


def probe_table(table):
    # The same guarded fallback is supplied by both transport and auth.
    # Keep both physical records in the inventory. Only coalesce them for
    # the compiler after checking both declarations and guard chains.
    name = "XSSH_MSG_USERAUTH_SUCCESS"
    rows = table["macros"][name]
    if len(rows) != 2 or any(row["declaration"] != f"define {name} 52u" or
            list(row["guards"]) != ["ifndef XSSH_DECLARATIONS_H", f"ifndef XRT_SSH_{module}_H",
                              f"if defined(XSSH_FEATURE_{module})", f"if !defined({name})"]
            for row, module in zip(rows, ("TRANSPORT_STATE", "AUTH_MESSAGE"))):
        raise ValueError("review the two XSSH_MSG_USERAUTH_SUCCESS definitions")
    return {**table, "macros": {**table["macros"], name: rows[:1]}}


def wire(items):
    return {name: rows for name, rows in items.items() if "if defined(XSSH_FEATURE_WIRE)" in rows[0]["guards"]}


def expected_api():
    span = '@c_span(0,"const void*","size_t")'
    out = '@c_span(0,"void*","size_t")'
    names = '@c_text_view(0)'
    values = {"Byte": "c_uchar", "Bool": "bool", "U32": "c_uint", "U64": "uint64"}
    for source in ("bytes", "Buffer"):
        cursor = f"{source} input, c_size position=0"
        yield "WireReader", "ReaderInit", span + " @c_outputs(2,3)", f"init({source} input) as (bool, c_size)"
        yield "WireReader", "ReaderRemaining", span, f"remaining({cursor}) as c_size"
        for field in (*values, "String", "Mpint", "SignedMpint", "Bytes"):
            args, slots = cursor, "-1,3,4"
            result = values.get(field, "WireRange")
            if field == "Bytes":
                args = f"{source} input, c_size count, c_size position=0"
                slots = "-1,4,5"
            if field == "SignedMpint":
                result, slots = "WireRange, bool", "-1,3,4,5"
            yield ("WireReader", "Read" + field, f"{span} @c_outputs({slots})",
                   f"read{field}({args}) as (c_int, {result}, c_size)")
        yield "Banner", "BannerRead", span + " @c_outputs(-1,2,3)", f"read({source} input) as (c_int, WireRange, c_size)"

    yield "WireWriter", "WriterInit", out + " @c_outputs(2,3)", "init(Buffer output) as (bool, c_size)"
    yield "WireWriter", "WriterRemaining", out, "remaining(Buffer output, c_size size=0) as c_size"
    yield "WireWriter", "WriterReserve", out, "reserve(Buffer output, c_size count, c_size size=0) as c_int"
    yield ("WireWriter", "WriterReserveInputs",
           out + ' @c_array_group(3,2,1,"size_t",3) @c_array_record(3,"xbytesview")'
                 ' @c_array_span_field(3,"Data","Size",0,"const uint8_t*","size_t")',
           "reserveInputs(Buffer output, c_size count, array<bytes> inputs, int inputCount=-1, c_size size=0) as c_int")
    for field in (*values, "NameList", "Banner", "Bytes", "String", "Mpint", "SignedMpint"):
        signed = field == "SignedMpint"
        text = field in ("NameList", "Banner")
        kind = values.get(field, "string" if text else "bytes")
        extra = "" if field in values else " @c_text_view(1)" if text else " @c_bytes_view(1)"
        argument = kind + " value" + (", bool negative" if signed else "")
        yield ("WireWriter", "BannerWrite" if field == "Banner" else "Write" + field,
               f"{out}{extra} @c_outputs(-1,{5 if signed else 4})",
               f"write{field}(Buffer output, {argument}, c_size size=0) as (c_int, c_size)")
    yield "NameList", "NameValid", names, "nameValid(string name) as bool"
    yield "NameList", "LanguageValid", names, "languageValid(string language) as bool"
    yield "NameList", "NameListValid", names, "valid(string names) as bool"
    yield "NameList", "NameListHasDuplicate", names, "hasDuplicate(string names) as bool"
    yield "NameList", "NameListContains", names + " @c_text_view(1)", "contains(string names, string name) as bool"
    yield ("NameList", "NameListFirstMatch", names + " @c_text_view(1) @c_outputs(-1,2)",
           "firstMatch(string preferred, string available) as (c_int, WireRange)")


def check_adapter(suffix, body):
    # Width-compatible parameters (e.g. length and cursor) can be interchanged
    # without a compiler diagnostic. Check the physical call and the projection.
    specials = {
        "ReaderInit": ("&r, (xbytesview){data, length}", "*position = r.Position;"),
        "WriterInit": ("&w, data, capacity", "*size = w.Size;"),
        "ReaderRemaining": ("&r", "xsshreader r = {{data, length}, position};"),
        "WriterRemaining": ("&w", "xsshwriter w = {data, capacity, size};"),
        "WriterReserve": ("&w, count", "xsshwriter w = {data, capacity, size};"),
        "WriterReserveInputs": ("&w, count, inputs, inputCount", "xsshwriter w = {data, capacity, size};"),
        "NameListFirstMatch": ("preferred, available, &match", "match.Data - preferred.Data"),
        "BannerRead": ("input, &banner, consumed", "banner.Data - input.Data"),
    }
    if suffix in specials:
        args, projection = specials[suffix]
    elif suffix.startswith("Read"):
        args = {"ReadBytes": "&r, count, &view", "ReadString": "&r, &view", "ReadMpint": "&r, &view",
                "ReadSignedMpint": "&r, &view, negative"}.get(suffix, "&r, value")
        projection = "*next = r.Position;"
    else:
        args = "&w, value, negative" if suffix == "WriteSignedMpint" else "&w, value"
        projection = "*next = w.Size;"
    symbol = "xrtSsh" + suffix
    if (re.findall(r"\b(xrt\w+)\(", body) != [symbol] or f"{symbol}({args});" not in body
            or projection not in body):
        raise ValueError(f"incorrect projection or physical arguments for {symbol}")


def packet(items):
    guards = {"if defined(XSSH_FEATURE_PACKET)", "if defined(XSSH_FEATURE_PACKET_RANDOM)"}
    return {name: rows for name, rows in items.items() if guards.intersection(rows[0]["guards"])}


def packet_api():
    plain = '@c_span(0,"void*","size_t")'
    writer = plain + ' @c_bytes_view(1)'
    cursor = "c_size size=0, bool trackSequence=true) as (c_int, c_uint, c_size)"
    yield ("PacketMeasure", "@c_outputs(-1,2,3)",
           "measure(c_size payloadSize, c_size blockSize=0) as (c_int, c_uchar, c_uint)")
    yield "SecurePadding", plain + ' @c_null(2,"void*")', "securePadding(Buffer output) as bool"
    yield ("PacketWrite", writer + ' @c_sync_callback(4,-1,0,"last","xlang_xssh_packet.h") @c_outputs(-1,9,10)',
           "write(Buffer output, bytes payload, c_size blockSize, c_uint sequence, func(Padding) as bool padding, " + cursor)
    yield ("PacketWriteSecure", writer + " @c_outputs(-1,7,8)",
           "writeSecure(Buffer output, bytes payload, c_size blockSize=0, c_uint sequence=0, " + cursor)
    for source in ("bytes", "Buffer"):
        yield ("PacketRead", '@c_span(0,"const void*","size_t") @c_outputs(-1,7,8,9)',
               f"read({source} input, c_size blockSize=0, c_uint limit=0, c_uint sequence=0, c_size position=0, "
               "bool trackSequence=true) as (c_int, PacketView, c_uint, c_size)")


def packet_mapping(table):
    text = (PACKAGE / "src/packet.xl").read_text(encoding="utf8")
    header = (PACKAGE / "include/xlang_xssh_packet.h").read_text(encoding="utf8")
    constants = {key: int(row["declaration"].split()[2].removesuffix("u"))
                 for key, (row,) in packet(table["macros"]).items()}
    if (len(constants) != 4 or set(packet(table["records"])) != {"xsshpacketview"} or
            set(packet(table["callbacks"])) != {"xsshpaddingproc"}):
        raise ValueError("review the XSSH packet inventory")
    decl = 'export extern "XL6SshPadding*" class Padding @header("xlang_xssh_packet.h") @lifetime("callback")'
    required = [*(f"export const c_uint {key} = {value}" for key, value in constants.items()), decl,
                "native point handle", 'extern "Size" @c_field get size() as c_size',
                'extern "Written" @c_field get written() as c_size',
                *(f'extern "xl6SshPaddingWrite" @no_raise @c_span(0,"const void*","size_t") func write({kind} value) as bool'
                  for kind in ("bytes", "Buffer")), "end",
                'export extern "XL6SshPacketView" struct PacketView @header("xlang_xssh_packet.h")',
                "c_uint Sequence", "c_uint PacketSize", "c_uchar PaddingSize", "WireRange Payload", "WireRange Padding",
                "end", "export class Packet"]
    mapping = {}
    for suffix, attrs, signature in packet_api():
        direct = suffix in ("PacketMeasure", "SecurePadding")
        upstream = "xrtSsh" + suffix
        symbol = upstream if direct else "xl6Ssh" + suffix
        line = f'static extern "{symbol}" @header("xlang_xssh_packet.h") @no_raise {attrs} func {signature}'
        mapping.setdefault(upstream, dict(owner="Packet", symbol=symbol, direct=direct, overloads=[]))["overloads"].append(line)
        required.append(line)
    required.append("end")
    actual = [line.strip() for line in text.splitlines() if line.strip()]
    if (actual[4:] != required[4:] or sorted(actual[:4]) != sorted(required[:4]) or
            set(mapping) != set(packet(table["functions"]))):
        raise ValueError("unexpected XSSH packet declaration")
    # Check argument order, null tracking and complete initialization of
    # temporary padding before it can become part of a native packet.
    compact = " ".join(header.split())
    checked = (
        "if (length > output->Size - output->Written) return false;",
        "if (length) memcpy(output->Data + output->Written, input, length); output->Written += length;",
        "XL6SshPadding out = {data, count, 0}; return source->Call(&out, source->User) && out.Written == count;",
        "uint32 Sequence, PacketSize; uint8 PaddingSize; XL6SshRange Payload, Padding;",
        "xsshreader reader = {{data, length}, position};",
        "xrtSshPacketRead(&reader, blockSize, limit, track ? &sequence : NULL, &packet);",
        "*after = sequence; *next = reader.Position; if (code == XSSH_OK)",
        "packet.Sequence, packet.PacketSize, packet.PaddingSize,",
        "{(size_t)(packet.Payload.Data - (cbytes)data), packet.Payload.Size}",
        "{(size_t)(packet.Padding.Data - (cbytes)data), packet.Padding.Size}",
        "*value = (XL6SshPacketView){0};",
        "XL6SshPaddingSource source = {callback, user};",
        "xrtSshPacketWrite(&writer, payload, blockSize, track ? &sequence : NULL, "
        "callback ? xl6SshPaddingInvoke : NULL, &source);",
        "xrtSshPacketWriteSecure(&writer, payload, blockSize, track ? &sequence : NULL);",
    )
    if (any(compact.count(token) != 1 for token in checked) or
            compact.count("xsshwriter writer = {data, capacity, size};") != 2 or
            compact.count("*after = sequence; *next = writer.Size; return code;") != 2 or
            sorted(re.findall(r"\b(xrt\w+)\(", header)) != sorted(k for k, v in mapping.items() if not v["direct"])):
        raise ValueError("unexpected XSSH packet projection or callback")
    return mapping, constants


def codec(items):
    guards = {f"if defined(XSSH_FEATURE_{name})" for name in
              ("PACKET_AES_GCM", "PACKET_CODEC", "PACKET_CODEC_RANDOM")}
    return {name: rows for name, rows in items.items() if guards.intersection(rows[0]["guards"])}


def codec_mapping(table):
    language = (PACKAGE / "src/codec.xl").read_text(encoding="utf8")
    header = (PACKAGE / "include/xlang_xssh_codec.h").read_text(encoding="utf8")
    native = (PACKAGE / "native/codec.c").read_text(encoding="utf8")
    constants = {key: int(row["declaration"].split()[2].removesuffix("u"))
                 for key, (row,) in codec(table["macros"]).items()}
    expected = {f"export const c_uint {key} = {value}" for key, value in constants.items()}
    for key, (row,) in codec(table["enumerators"]).items():
        constants[key] = int(row["declaration"].split("=")[1].strip())
        expected.add(f"export const c_int {key} = {constants[key]}")
    rows = [line.strip() for line in language.splitlines() if line.strip()]
    if (len(constants) != 6 or sorted(expected) != sorted(line for line in rows if line.startswith("export const "))
            or set(codec(table["records"])) != {"xsshaesgcm", "xsshpacketmode", "xsshpacketneed", "xsshpacketcodec"}
            or "c_size WireSize c_size PlainSize c_uint PacketSize end" not in " ".join(rows)):
        raise ValueError("review XSSH packet codec types and constants")

    mapping = {}
    for owner, prefix, adapter, operations in (
        ("AesGcm", "AesGcm", "Cipher", "Measure Init Clear Invocation Write Read"),
        ("PacketCodec", "PacketCodec", "Codec",
         "Init Clear SetReadAesGcm SetWriteAesGcm ResetReadSequence ResetWriteSequence Inspect WriteMeasure "
         "WritePrepareWithPadding WriteCommit WriteAbort WriteWithPadding Read WritePrepare Write"),
    ):
        decl = (f'export extern "XL6Ssh{adapter}*" class {owner} @header("xlang_xssh_codec.h") '
                f'@lifetime("owned") @policy("xl6Ssh{adapter}Policy") @scope("XL6SshScope")')
        if rows.count(decl) != 1:
            raise ValueError("missing XSSH scoped state " + owner)
        start = rows.index(decl) + 1
        block = rows[start:rows.index("end", start)]
        for token in (f"@factory(0,0,_drop{adapter}) func open() as {owner}",
                      'extern "xl6ForeignViewCloseV1" @no_raise @c_control(0) @c_result("bool_status") func close()'):
            if sum(token in line for line in block) != 1:
                raise ValueError("invalid XSSH codec owner " + owner)
        for op in operations.split():
            name = "xrtSsh" + prefix + op
            direct = name == "xrtSshAesGcmMeasure"
            symbol = name if direct else "xl6Ssh" + adapter + op
            method = op[0].lower() + op[1:]
            targets = [line for line in block if f" func {method}(" in line]
            if (len(targets) != (2 if op in ("Read", "Inspect") else 1) or
                    any(f'extern "{symbol}" @no_raise' not in line for line in targets)):
                raise ValueError("invalid XSSH codec method " + name)
            if op in ("Read", "Inspect") and {t.split(f" func {method}(")[1].split()[0] for t in targets} != {"Buffer", "bytes"}:
                raise ValueError("missing XSSH codec input overload " + name)
            if not direct:
                bodies = re.findall(r"\b" + symbol + r"\([^;{}]*\)\s*\{(.*?)(?=\nstatic inline|\n#endif|\Z)", header, re.S)
                if len(bodies) != 1 or name + "(" not in bodies[0]:
                    raise ValueError("wrong XSSH native operation " + name)
            mapping[name] = dict(owner=owner, symbol=symbol, direct=direct, overloads=targets)
    if set(mapping) != set(codec(table["functions"])):
        raise ValueError("review XSSH packet codec inventory")
    for token, count in (('@c_sync_callback(2,-1,0,"last","xlang_xssh_packet.h")', 2),
                         ('@c_sync_callback(3,-1,0,"last","xlang_xssh_packet.h")', 1),
                         ('@c_bytes_view(0) @c_bytes_view(1)', 3),
                         ('@c_outputs(-1,6,7) func read(', 2),
                         ('@c_outputs(-1,9,10,11) func read(', 2),
                         ('@c_outputs(-1,4) func inspect(', 2),
                         ('@c_outputs(-1,7) func write', 2),
                         ('@c_outputs(-1,5) func write', 2)):
        if language.count(token) != count:
            raise ValueError("review XSSH codec buffer or callback " + token)
    for token, count in (("if (*active)", 1), ("*active = true;", 1), ("**(bool**)scope = false;", 1),
                         (".CallBegin = beginState, .CallEnd = endState, .Busy = busyState", 2),
                         ("XL6_FOREIGN_VIEW_DEFER_ACTIVE_DESTROY | XL6_FOREIGN_VIEW_DESTROY_OWNS_NATIVE_SCOPE", 2),
                         ("xl6SshCipherClear(state);", 1), ("xl6SshCodecClear(state);", 1)):
        if native.count(token) != count:
            raise ValueError("review XSSH codec release and reentry " + token)
    return mapping, constants


def channel(items):
    guards = {"if defined(XSSH_FEATURE_CHANNEL_WINDOW)", "if defined(XSSH_FEATURE_CHANNEL_STATE)"}
    return {name: rows for name, rows in items.items() if guards.intersection(rows[0]["guards"])}


def channel_mapping(table):
    language = (PACKAGE / "src/channel.xl").read_text(encoding="utf8")
    source = " ".join((PACKAGE / "include/xlang_xssh_channel.h").read_text(encoding="utf8").split())
    records = channel(table["records"])
    if set(records) != {"xsshchannelwindow", "xsshchannelstate"}:
        raise ValueError("review XSSH channel record selection")
    types = {"uint32": "c_uint", "uint64": "uint64", "bool": "bool"}
    for kind in ("Window", "State"):
        name = "xsshchannel" + kind.lower()
        expected = [f'{types[c]} {field}' for c, field in
                    (s.split() for s in records[name][0]["fieldDeclarations"])]
        body, = re.findall(rf'^export extern "{name}" struct Channel{kind} .*?\n(.*?)^end$', language, re.M | re.S)
        if [s.strip() for s in body.strip().splitlines()] != expected:
            raise ValueError("review XSSH channel fields " + name)
    mapping = {}
    stem = '@header("xlang_xssh_channel.h") @no_raise '
    def bind(op, attributes, signature, direct=False):
        name = "xrtSshChannel" + op
        symbol = name if direct else "xl6SshChannel" + op
        line = f'static extern "{symbol}" {stem}{attributes} func {signature}'
        mapping[name] = dict(owner="Channel", symbol=symbol, direct=direct, overloads=[line])

    bind("WindowInit", "@c_outputs(5,6)", "windowInit(c_uint sendWindow, c_uint sendMaxPacket, "
         "c_uint receiveWindow, c_uint receiveMaxPacket, c_uint threshold) as (bool, ChannelWindow)")
    bind("StateInit", "@c_output(0,1)", "stateInit() as ChannelState")
    if ("*window = (xsshchannelwindow){0}; *ok = xrtSshChannelWindowInit(window, send, sendPacket, "
            "receive, receivePacket, threshold);" not in source or "return xrtSshChannelStateInit(state);" not in source):
        raise ValueError("review XSSH channel initialization")
    for kind, queries, steps in (
        ("Window", "SendLimit ReceiveAdjustLimit ReceiveAdjustReady",
         "SendCommit SendAdjust ReceiveCommit ReceiveConsume ReceiveAdjustCommit ReceiveGrantCommit"),
        ("State", "CanSendData CanReceiveData CanSendRequest CloseReplyNeeded Closed",
         "LocalEofCommit RemoteEofCommit LocalCloseCommit RemoteCloseCommit"),
    ):
        for op in queries.split():
            result = "c_uint" if op.endswith("Limit") else "bool"
            bind(op, "@c_ref(0)", f"{op[0].lower() + op[1:]}(Channel{kind} value) as {result}", True)
        for op in steps.split():
            amount = kind == "Window"
            parameter = ", c_uint amount" if amount else ""
            bind(op, f"@c_ref(0) @c_outputs(-1,{2 if amount else 1})",
                 f"{op[0].lower() + op[1:]}(Channel{kind} value{parameter}) as (c_int, Channel{kind})")
            body, = re.findall(rf"xl6SshChannel{op}\([^;{{}}]*\) \{{ (.*?) \}}", source)
            arg = ", amount" if amount else ""
            if body != f"*result = *value; return xrtSshChannel{op}(result{arg});":
                raise ValueError("wrong XSSH channel transition " + op)
    block, = re.findall(r"^export class Channel\n(.*?)^end$", language, re.M | re.S)
    actual = sorted(line.strip() for line in block.splitlines() if line.strip())
    if set(mapping) != set(channel(table["functions"])) or actual != sorted(row["overloads"][0] for row in mapping.values()):
        raise ValueError("review XSSH channel operations")
    return mapping


def reply_queue(items):
    return {name: rows for name, rows in items.items() if "if defined(XSSH_FEATURE_REPLY_QUEUE)" in rows[0]["guards"]}


def reply_mapping(table):
    text = (PACKAGE / "src/reply_queue.xl").read_text(encoding="utf8")
    native = " ".join((PACKAGE / "native/reply_queue.c").read_text(encoding="utf8").split())
    header = " ".join((PACKAGE / "include/xlang_xssh_reply_queue.h").read_text(encoding="utf8").split())
    start = ('extern "xl6SshReplyQueueDrop" @header("xlang_xssh_reply_queue.h") @no_raise '
             'func _dropReplyQueue(ReplyQueue value)\n\nexport extern "xsshreplyqueue*" class ReplyQueue '
             '@header("xlang_xssh_reply_queue.h") @lifetime("owned") @policy("xl6SshReplyQueuePolicy")\n'
             '    native point handle\n')
    end = ('    extern "xl6ForeignViewCloseV1" @no_raise @c_control(0) @c_result("bool_status") func close()\nend\n')
    if not text.startswith(start) or not text.endswith(end):
        raise ValueError("unexpected XSSH reply queue lifetime")
    expected = {
        "Init": ('Open', '@c_result("owned_view") @factory(1,0,_dropReplyQueue) func open(c_size capacity) as ReplyQueue'),
        "Count": (None, '@c_const(0) get count() as c_size'),
        "Push": (None, 'func push(uint64 token) as c_int'),
        "Front": ('Front', '@c_const(0) @c_outputs(-1,1) func front() as (c_int, uint64)'),
        "Pop": ('Pop', '@c_outputs(-1,1) func pop() as (c_int, uint64)'),
        "Rebind": ('Resize', 'func resize(c_size capacity) as c_int'),
    }
    result = {}
    for suffix, (adapter, signature) in expected.items():
        name = "xrtSshReplyQueue" + suffix
        symbol = "xl6SshReplyQueue" + adapter if adapter else name
        prefix = "static " if suffix == "Init" else ""
        line = f'{prefix}extern "{symbol}" @no_raise {signature}'
        result[name] = dict(owner="ReplyQueue", symbol=symbol, direct=adapter is None, overloads=[line])
        if suffix in ("Front", "Pop"):
            body = f"{{ *token = 0; return {name}(queue, token); }}"
            if not re.search(rf"{symbol}\([^;{{}}]*\) {re.escape(body)}", header):
                raise ValueError("unexpected XSSH reply queue output " + name)
    actual = sorted(line.strip() for line in text[len(start):-len(end)].splitlines())
    if set(result) != set(reply_queue(table["functions"])) or actual != sorted(r["overloads"][0] for r in result.values()):
        raise ValueError("unexpected XSSH reply queue operations")
    required = ("xrtSshReplyQueueInit(queue, tokens, capacity)", "capacity < queue->Count",
                "return xrtSshReplyQueueRebind(queue, previous, capacity);",
                "xrtSshReplyQueueRebind(queue, next, capacity);",
                "status == XSSH_OK ? previous : next;", "if (unused) xrtFree(unused);",
                "if (queue->Tokens) xrtFree(queue->Tokens); xrtFree(queue);",
                ".Destroy = destroyReplyQueue, .DestroyUnadopted = destroyReplyQueue")
    if native.count("capacity > SIZE_MAX / sizeof(uint64)") != 2 or not all(item in native for item in required):
        raise ValueError("unexpected XSSH reply queue storage")
    return result


def channel_core(items):
    return {name: rows for name, rows in items.items() if "if defined(XSSH_FEATURE_CHANNEL_CORE)" in rows[0]["guards"]}


def core_mapping(table):
    text = (PACKAGE / "src/channel_core.xl").read_text(encoding="utf8")
    header = (PACKAGE / "include/xlang_xssh_channel_core.h").read_text(encoding="utf8")
    bodies = dict(re.findall(r"^static inline \w+ xl6SshChannelCore(\w+)\(.*?\n\{\n(.*?)^\}", header, re.M | re.S))
    phases = {key: int(row["declaration"].split("=")[1]) for key, (row,) in channel_core(table["enumerators"]).items()}
    expected = [f"export const c_uint {key} = {val}" for key, val in sorted(phases.items(), key=lambda pair: pair[1])]
    expected += ['', 'export extern "xsshchannelcore" struct ChannelCore @header("xlang_xssh_channel_core.h")']
    types = {"xsshchannelwindow": "ChannelWindow", "xsshchannelstate": "ChannelState",
             "uint32": "c_uint", "xsshchannelcorephase": "c_uint", "bool": "bool"}
    fields = table["records"]["xsshchannelcore"][0]["fieldDeclarations"]
    expected += [f"    {types[c]} {field}" for c, field in (item.split() for item in fields)]
    expected += ["end", "", "export class Core"]
    mapping = {}

    def bind(op, params, result, attrs, body=None):
        api = "xrtSshChannelCore" + op
        target = api if body is None else "xl6SshChannelCore" + op
        method = op[0].lower() + op[1:]
        line = (f'static extern "{target}" @header("xlang_xssh_channel_core.h") @no_raise {attrs} '
                f'func {method}({params}) as {result}')
        expected.append("    " + line)
        mapping[api] = dict(owner="Core", symbol=target, direct=body is None, overloads=[line])
        if body is not None and " ".join(bodies.pop(op, "").split()) != body:
            raise ValueError("unexpected XSSH channel core adapter " + op)

    receive = "c_uint receiveWindow, c_uint receiveMaxPacket, c_uint threshold"
    init = "*core = (xsshchannelcore){0}; *ok = "
    bind("OpenInit", "c_uint local, " + receive, "(bool, ChannelCore)", "@c_outputs(4,5)",
         init + "xrtSshChannelCoreOpenInit(core, local, receive, receivePacket, threshold);")
    bind("AcceptInit", "c_uint local, c_uint sender, c_uint window, c_uint maxPacket, " + receive,
         "(bool, ChannelCore)", "@c_outputs(7,8)",
         "xsshchannelopen message = {.Sender = sender, .Window = window, .MaxPacket = packet}; "
         + init + "xrtSshChannelCoreAcceptInit(core, local, &message, receive, receivePacket, threshold);")
    value = "ChannelCore value"
    bind("Clear", value, "ChannelCore", "@c_ref(0) @c_output(1,1)",
         "*result = *core; xrtSshChannelCoreClear(result); return 1;")
    bind("Phase", value, "c_uint", "@c_ref(0)", "return (uint32)xrtSshChannelCorePhase(core);")
    bind("Ids", value, "(bool, c_uint, c_uint)", "@c_ref(0) @c_outputs(1,2,3)",
         "*local = 0; *remote = 0; *ok = xrtSshChannelCoreIds(core, local, remote);")
    for op in ("Open", "Closed", "SendLimit", "AdjustReady", "AdjustLimit", "CanSendRequest", "CanReceiveRequest"):
        bind(op, value, "c_uint" if op.endswith("Limit") else "bool", "@c_ref(0)")
    bind("RecipientCheck", value + ", c_uint recipient", "c_int", "@c_ref(0)")

    messages = {
        "ConfirmationCommit": "xsshchannelconfirmation message = {.Recipient = recipient, .Sender = sender, "
                              ".Window = window, .MaxPacket = maxPacket}; ",
        "FailureCommit": "xsshchannelopenfailure message = {.Recipient = recipient, .Reason = reason}; ",
        "AdjustReceiveCommit": "xsshchanneladjust message = {.Recipient = recipient, .Bytes = amount}; ",
    }
    changes = {
        "ConfirmationCommit": "recipient sender window maxPacket", "FailureCommit": "recipient reason",
        "AcceptCommit": "", "RejectCommit": "reason", "DataSendCommit": "amount",
        "DataReceiveCommit": "recipient amount", "DataConsume": "amount", "AdjustSendCommit": "amount",
        "AdjustReceiveCommit": "recipient amount", "EofSendCommit": "", "EofReceiveCommit": "recipient",
        "CloseSendCommit": "", "CloseReceiveCommit": "recipient",
    }
    for op, params in changes.items():
        args = params.split()
        suffix = ", &message" if op in messages else "".join(", " + a for a in args)
        body = messages.get(op, "") + f"*result = *core; return xrtSshChannelCore{op}(result{suffix});"
        bind(op, value + "".join(", c_uint " + a for a in args), "(c_int, ChannelCore)",
             f"@c_ref(0) @c_outputs(-1,{len(args) + 1})", body)
    if (text.splitlines() != expected + ["end"] or bodies or
            set(mapping) != set(channel_core(table["functions"]))):
        raise ValueError("unexpected XSSH channel core surface")
    return mapping, phases


def language_mapping(table, manifest):
    if manifest != MANIFEST:
        raise ValueError("unexpected XSSH package manifest")
    text = (PACKAGE / "src/wire.xl").read_text(encoding="utf8")
    header = (PACKAGE / "include/xlang_xssh_wire.h").read_text(encoding="utf8")
    result = 'export extern "XL6SshRange" struct WireRange @header("xlang_xssh_wire.h")\n    c_size Offset\n    c_size Size\nend'
    if text.count(result) != 1 or "typedef struct XL6SshRange {\n    size_t Offset, Size;\n} XL6SshRange;" not in header:
        raise ValueError("unexpected XSSH output range")
    constants = {"XSSH_IDENTIFICATION_MAX": 255}
    for key, (row,) in wire(table["enumerators"]).items():
        constants[key] = int(row["declaration"].split("=")[1].strip())
    declarations = [f"export const {'c_uint' if key == 'XSSH_IDENTIFICATION_MAX' else 'c_int'} {key} = {value}"
                    for key, value in constants.items()]
    blocks = re.findall(r"^export class (\w+)\n(.*?)^end$", text, re.M | re.S)
    classes = {key: sorted(line.strip() for line in block.splitlines()) for key, block in blocks}
    outside = re.sub(r"^export class \w+\n.*?^end$", "", text.replace(result, ""), flags=re.M | re.S)
    if sorted(line for line in outside.splitlines() if line) != sorted(declarations) or len(blocks) != len(classes):
        raise ValueError("unexpected XSSH exports or constants")
    mapping, expected = {}, {}
    adapters = dict(re.findall(r"^static inline \w+ (xl6Ssh\w+)\(.*?\n\{\n(.*?)^\}", header, re.M | re.S))
    for owner, suffix, attrs, signature in expected_api():
        upstream = "xrtSsh" + suffix
        direct = owner == "NameList" and suffix != "NameListFirstMatch"
        target = upstream if direct else "xl6Ssh" + suffix
        line = f'static extern "{target}" @header("xlang_xssh_wire.h") @no_raise {attrs} func {signature}'
        expected.setdefault(owner, []).append(line)
        if not direct:
            body = adapters.get(target, "")
            check_adapter(suffix, body)
            if owner == "WireReader" and suffix.startswith("Read") and not suffix.startswith("Reader"):
                if "xsshreader r = {{data, length}, position};" not in body:
                    raise ValueError(f"reader cursor mismatch in {target}")
                if "WireRange" in signature and "r.Position - view.Size, view.Size" not in body:
                    raise ValueError(f"read range mismatch in {target}")
            if owner == "WireWriter" and not suffix.startswith("Writer"):
                if "xsshwriter w = {data, capacity, size};" not in body:
                    raise ValueError(f"writer cursor mismatch in {target}")
        row = mapping.setdefault(upstream, dict(owner=owner, symbol=target, direct=direct, overloads=[]))
        row["overloads"].append(line)
    if (classes != {key: sorted(lines) for key, lines in expected.items()} or
            set(adapters) != {r["symbol"] for r in mapping.values() if not r["direct"]} or
            set(mapping) != wire(table["functions"]).keys()):
        raise ValueError("incomplete or unexpected XSSH wire surface")
    packets, other = packet_mapping(table)
    codecs, values = codec_mapping(table)
    cores, phases = core_mapping(table)
    payloads, tags = message_mapping(PACKAGE, table)
    queues, limits = io_mapping(PACKAGE, table)
    terminal, options = pty_mapping(PACKAGE, table)
    request, names = request_mapping(PACKAGE, table)
    collection, defaults = channels_mapping(PACKAGE, table)
    transport, types = transport_mapping(PACKAGE, table)
    proposals, preferences = kex_mapping(PACKAGE, table)
    states, actions = state_mapping(PACKAGE, table)
    counters, thresholds = rekey_mapping(PACKAGE, table)
    flow, kinds = transport_core_mapping(PACKAGE, table)
    private, private_constants = identity_mapping(PACKAGE, table)
    keys, sizes = hostkey_mapping(PACKAGE, table)
    hosts, trust = known_host_mapping(PACKAGE, table)
    method, dimensions = method_mapping(PACKAGE, table)
    sessions, events = session_mapping(PACKAGE, table)
    exchange, steps = exchange_mapping(PACKAGE, table)
    auth, auth_constants = auth_mapping(PACKAGE, table)
    login, login_constants = auth_session_mapping(PACKAGE, table)
    forwards, forward_constants = forward_mapping(PACKAGE, table)
    connection, connection_constants = connection_mapping(PACKAGE, table)
    orchestration, session_constants = session_core_mapping(PACKAGE, table)
    tcp, tcp_constants = transport_tcp_mapping(PACKAGE, table)
    tcp_session, tcp_session_constants = session_tcp_mapping(PACKAGE, table)
    streams, stream_constants = stream_mapping(PACKAGE, table)
    clients, client_constants = client_mapping(PACKAGE, table)
    return (mapping | packets | codecs | channel_mapping(table) | reply_mapping(table) | cores | payloads | queues | terminal
            | request | collection | transport | proposals | states | counters | flow | keys | private | hosts | method | sessions | exchange | auth | login | forwards | connection | orchestration | tcp | tcp_session | streams | clients,
            constants | other | values | phases | tags | limits | options | names | defaults | types | preferences | actions | thresholds | kinds | sizes | private_constants | trust | dimensions | events | steps | auth_constants | login_constants | forward_constants | connection_constants | session_constants | tcp_constants | tcp_session_constants | stream_constants | client_constants)


MANIFEST = {
    "format": "xlang-package-1",
    "name": "xssh",
    "version": "1.0.0",
    "abiVersion": "1",
    "kind": "xlang-extlib",
    "artifact": {
        "kind": "source",
        "cSources": ["native/xssh.c", "native/codec.c", "native/reply_queue.c", "native/channel_io.c", "native/channels.c", "native/transport_core.c", "native/kex_session.c", "native/kex_exchange.c", "native/auth_session.c", "native/connection.c", "native/session_core.c", "native/transport_tcp.c", "native/session_tcp.c", "native/stream.c", "native/client.c"],
        "xlSources": ["src/wire.xl", "src/packet.xl", "src/codec.xl", "src/channel.xl", "src/reply_queue.xl", "src/channel_core.xl", "src/messages.xl",
                      "src/channel_io.xl", "src/pty.xl", "src/requests.xl", "src/channels.xl", "src/transport.xl", "src/kexinit.xl", "src/transport_state.xl", "src/rekey.xl", "src/transport_core.xl", "src/hostkey.xl", "src/identity.xl", "src/known_hosts.xl", "src/kex_method.xl", "src/kex_session.xl", "src/kex_exchange.xl", "src/auth.xl", "src/auth_session.xl", "src/forward.xl", "src/connection.xl", "src/session_core.xl", "src/transport_tcp.xl", "src/session_tcp.xl", "src/stream.xl", "src/client.xl"],
        "includeDirs": ["include"],
        "runtimeSymbols": ["xl6ForeignTcpVisitV1", "xl6ForeignNetClientVisitV1", "xl6ErrorScopeBegin",
                           "xl6ErrorScopeEnd", "xl6CallbackFailureRecordV1",
                           "xl6ExecutionResourceEnterV1", "xl6ExecutionResourceLeaveV1",
                           "xl6NativeHandleAccessBeginV1", "xl6NativeHandleAccessEndV1",
                           "xl6NetResolverHandlePolicyV1Get", "xl6CancellationTokenHandlePolicyV1Get"],
        "xrtModules": [
            "XRT_MODULE_CORE",
            "XRT_MODULE_CANCEL",
            "XRT_MODULE_CODEC_BASE64",
            "XRT_MODULE_CRYPTO_AES_GCM",
            "XRT_MODULE_CRYPTO_ED25519_SIGN",
            "XRT_MODULE_CRYPTO_ED25519_VERIFY",
            "XRT_MODULE_CRYPTO_SHA1",
            "XRT_MODULE_CRYPTO_SHA256",
            "XRT_MODULE_CRYPTO_X25519",
            "XRT_MODULE_CRYPTO_X25519_KEYPAIR",
            "XRT_MODULE_EVENT", "XRT_MODULE_FUTURE",
            "XRT_MODULE_INT_MAP",
            "XRT_MODULE_MEMORY_DEBUG",
            "XRT_MODULE_NET_BUFFER",
            "XRT_MODULE_NET_TCP",
            "XRT_MODULE_NET_TCP_DIAL",
            "XRT_MODULE_NET_TCP_RETIRE",
            "XRT_MODULE_PEM",
            "XRT_MODULE_RANDOM_SECURE",
            "XRT_MODULE_SPIN",
            "XRT_MODULE_UNICODE",
            "XRT_MODULE_VALUE_CONTAINER",
        ]
    },
    "links": [],
    "loadlibs": [],
    "dependencies": []
}


HOST_IMPORTS = [
    "xrtAesGcmDecrypt", "xrtAesGcmEncrypt", "xrtAesGcmInit",
    "xrtAesGcmTagSize", "xrtAtomic32FetchAdd", "xrtAtomic32Init",
    "xrtBase64Decode", "xrtBase64Encode", "xrtCallocAt",
    "xrtCancelDestroy", "xrtCancelUnwatch", "xrtCancelWatch",
    "xrtEd25519Public", "xrtEd25519Sign", "xrtEd25519Verify",
    "xrtErrorCreate", "xrtErrorFind", "xrtErrorFree",
    "xrtErrorIs", "xrtErrorRef", "xrtFreeAt",
    "xrtFutureDestroy", "xrtGetError", "xrtIntMapConstGet",
    "xrtIntMapCount", "xrtIntMapGet", "xrtIntMapGetOrAdd",
    "xrtIntMapHas", "xrtIntMapInit", "xrtIntMapIterBegin",
    "xrtIntMapIterEnd", "xrtIntMapIterNext", "xrtIntMapRemove",
    "xrtIntMapSetDrop", "xrtIntMapUnit", "xrtMallocAt",
    "xrtNetBufAppend", "xrtNetBufAppendBorrow", "xrtNetBufAppendRef",
    "xrtNetBufAppendTake", "xrtNetBufCancel", "xrtNetBufClear",
    "xrtNetBufCommit", "xrtNetBufConsume", "xrtNetBufEmpty",
    "xrtNetBufFind", "xrtNetBufFront", "xrtNetBufInit",
    "xrtNetBufMove", "xrtNetBufPeek", "xrtNetBufPullup",
    "xrtNetBufReserve", "xrtNetBufSize", "xrtNetDial",
    "xrtNetEngineAfter", "xrtNetEngineTimerCancelCurrent", "xrtNetStreamAbort",
    "xrtNetStreamAvailable", "xrtNetStreamClose", "xrtNetStreamPause",
    "xrtNetStreamPending", "xrtNetStreamResume", "xrtNetStreamSendBuffer",
    "xrtNetStreamSetEvents", "xrtNetStreamState", "xrtNetStreamWorker",
    "xrtNetWorkerBufPool", "xrtNetWorkerEngine", "xrtNetWorkerIndex",
    "xrtNetWorkerIsCurrent", "xrtPemDecode", "xrtPemFind",
    "xrtPromiseCancel", "xrtPromiseCancelToken", "xrtPromiseClose",
    "xrtPromiseCreate", "xrtPromiseDestroy", "xrtPromiseReject",
    "xrtPromiseResolve", "xrtReallocAt", "xrtSecureRandom",
    "xrtSecureZero", "xrtSetError", "xrtSetErrorInfo",
    "xrtSetErrorKind", "xrtSha1Final", "xrtSha1Init",
    "xrtSha1Update", "xrtSha256", "xrtSha256Final",
    "xrtSha256Init", "xrtSha256Update", "xrtSpinInit",
    "xrtSpinLock", "xrtSpinUnit", "xrtSpinUnlock",
    "xrtTakeError", "xrtTimer", "xrtUtf8Valid",
    "xrtX25519KeyPair", "xrtX25519Public", "xrtX25519Shared",
]


def audit(xrt, sdk, out):
    out.mkdir(parents=True)
    table = lock_inputs(xrt, out)
    manifest = json.loads((PACKAGE / "xlang.package.json").read_bytes())
    mapping, constants = language_mapping(table, manifest)
    fields = {name: list(field_names(record.get("fieldDeclarations", [])))
              for name, (record,) in table["records"].items()}
    modules = manifest["artifact"]["xrtModules"]
    flags = ["gcc", "-std=gnu11", "-O2", "-Wall", "-Wextra", "-Werror",
             "-I", sdk, "-I", PACKAGE / "include", *(f"-D{name}" for name in modules)]
    env = dict(os.environ)
    # Inspect the actual package translation unit, including private helpers.
    unit = PACKAGE / "native/xssh.c"
    probe = out / "abi.c"
    numbers = {name: value for name, value in constants.items() if isinstance(value, int)}
    strings = "".join(f"SAME(__builtin_strcmp({name}, {json.dumps(value)}), 0);\n"
                      for name, value in constants.items() if isinstance(value, str))
    write_text(probe, declaration_probe(probe_table(table), numbers,
               include='#include "../native/xssh.c"\n#include "xlang_xssh_packet.h"\n#include "xlang_xssh_channel_core.h"\n#include "xlang_xssh_messages.h"\n#include "xlang_xssh_pty.h"\n#include "xlang_xssh_requests.h"\n#include "xlang_xssh_transport.h"\n#include "xlang_xssh_kexinit.h"\n#include "xlang_xssh_transport_state.h"\n#include "xlang_xssh_rekey.h"\n#include "xlang_xssh_hostkey.h"\n#include "xlang_xssh_identity.h"\n#include "xlang_xssh_known_hosts.h"\n#include "xlang_xssh_kex_method.h"\n#include "xlang_xssh_kex_session.h"\n#include "xlang_xssh_kex_exchange.h"\n#include "xlang_xssh_auth.h"\n#include "xlang_xssh_auth_session.h"\n#include "xlang_xssh_forward.h"\n#include "xlang_xssh_connection.h"\n#include "xlang_xssh_session_core.h"\n#include "xlang_xssh_transport_tcp.h"\n#include "xlang_xssh_session_tcp.h"\n#include "xlang_xssh_stream.h"\n#include "xlang_xssh_client.h"', api="XRT_API") + strings
               + "SAME(sizeof(xsshauthexhaustion), sizeof(uint32));\n"
               + "SAME(sizeof(xsshtransportphase), sizeof(uint32)); SAME(sizeof(xsshrole), sizeof(uint32));\n"
               + "SAME(sizeof(xsshtransportdirection), sizeof(uint32)); SAME(sizeof(xsshtransportpacketkind), sizeof(uint32));\n"
               + "SAME(sizeof(xsshchannelcorephase), sizeof(uint32));\n"
               + "SAME(sizeof(xsshchanneliostream), sizeof(uint32)); SAME(sizeof(xsshchanneliopending), sizeof(uint32));\n"
               + "TYPE(xsshcode, int); TYPE(uint8, unsigned char); TYPE(uint32, unsigned int);\n"
               + "SAME(sizeof(XL6SshRange), 2 * sizeof(size_t)); SAME(offsetof(XL6SshRange, Size), sizeof(size_t));\n")
    run([*flags, "-fsyntax-only", probe], out, env)
    obj = out / "xssh.o"
    run([*flags, "-c", unit, "-o", obj], out, env, timeout=240)
    symbols = run(["nm", "-g", "--defined-only", obj], out, env)
    definitions = set(re.findall(r"^\w+\s+T\s+(\S+)$", symbols, re.M))
    helpers = {"__xrtSshClientFutureClear", "__xrtSshClientFutureNotify"}
    if delta := definitions ^ (table["functions"].keys() | helpers):
        raise ValueError(f"unexpected XSSH symbols: {sorted(delta)}")
    imports = xrt_imports(obj, out, env)
    catalog = set(re.findall(r"^XL6_HOST_XRT_SYMBOL\((\w+)\)$", HOST.read_text(encoding="utf8"), re.M))
    if imports != HOST_IMPORTS or not catalog.issuperset(imports):
        raise ValueError("unexpected XSSH host requirements")
    result = dict(revision=table["revision"], implementationSha256=sha256(PACKAGE / "vendor/xssh.h"),
                  sdkSha256=sha256(sdk / "xrt.h"), hostSha256=sha256(HOST),
                  inventorySha256=sha256(out / "xssh.json"), probeSha256=sha256(probe), unitSha256=sha256(unit),
                  compiler=run(["gcc", "--version"], out, env).splitlines()[0], coreModules=modules,
                  counts={key: len(table[key]) for key in ("functions", "aliases", "records", "macros",
                                                           "enumerators", "callbacks", "callbackFields")},
                  fields=sum(map(len, fields.values())), codecFields=fields, mapping=mapping, constants=constants,
                  codec=dict(exports=sorted(definitions - helpers), internal=sorted(helpers), resident=imports,
                             missing=[], objectSha256=sha256(obj)),
                  unmapped=sorted(table["functions"].keys() - mapping.keys()),
                  mappedRecords=sorted(wire(table["records"]) | packet(table["records"]) | codec(table["records"])
                                       | channel(table["records"]) | channel_core(table["records"])
                                       | messages(table["records"]) | pty(table["records"])
                                       | requests(table["records"]) | transport_messages(table["records"])
                                       | kexinit(table["records"]) | transport_state(table["records"]) | rekey(table["records"]) | transport_core(table["records"])
                                       | identity(table["records"]) | hostkey(table["records"]) | known_hosts(table["records"]) | kex_method(table["records"]) | kex_session(table["records"]) | kex_exchange(table["records"]) | auth_wire(table["records"])
                                       | auth_session(table["records"]) | forward_wire(table["records"])
                                       | connection_session(table["records"])
                                       | session_core(table["records"])
                                       | transport_tcp(table["records"])
                                       | session_tcp(table["records"])
                                       | session_reader(table["records"])
                                       | client_core(table["records"])
                                       | session_stream(table["records"])
                                       | client(table["records"])
                                       | {"xsshchannelsconfig": table["records"]["xsshchannelsconfig"]}
                                       | {k: v for k, v in channel_io(table["records"]).items() if k != "xsshchannelio"}),
                  mappedCallbacks=sorted(packet(table["callbacks"]) | channels(table["callbacks"]) | client(table["callbacks"])),
                  mappedCallbackFields=EVENT_FIELDS + CLIENT_FIELDS)
    write_text(out / "report.json", json.dumps(result, indent=2, sort_keys=True) + "\n")
    return result


def check_installed(package):
    artifact = json.loads((PACKAGE / "xlang.package.json").read_bytes())["artifact"]
    for name in (*artifact["xlSources"], *(p for p in artifact["cSources"] if p != "native/xssh.c"),
                 *(p.relative_to(PACKAGE) for p in (PACKAGE / "include").glob("*.h")), "vendor/xssh.h", "vendor/LICENSE",
                 "README.md",
                 *(p.relative_to(PACKAGE) for p in (PACKAGE / "native").glob("*.inc")),
                 *(f"examples/{name}.xl" for name in EXAMPLES)):
        if sha256(package / name) != sha256(PACKAGE / name):
            raise ValueError(f"restage the native xssh package before testing {name}")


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
            check_installed(xl.parent / "extlibs/xssh")
        audit(args.xrt.resolve(), xl.parent / "include", out / "audit")
        verify(xl, out / "runs", args.source, 180, source_root=PACKAGE, peers=("xssh",),
               contracts=CONTRACTS, examples=EXAMPLES)
    except (ValueError, KeyError, OSError, RuntimeError, subprocess.TimeoutExpired) as error:
        parser.exit(1, f"xssh verification failed: {error}\n")


if __name__ == "__main__":
    main()
