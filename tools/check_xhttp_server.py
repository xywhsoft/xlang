"""Verify the xhttp-server source or matched native candidate."""

import argparse
import json
from pathlib import Path
import subprocess

from check_xhttp_client import BINDINGS, verify
from check_xhttp_policy import artifacts
from check_xhttp_server_surface import ADAPTERS
from check_xjwt import sha256
from check_xrt_shared_consumer import verify as verify_shared


EXAMPLES = {
    "listener_address": "127.0.0.1\n127.0.0.2",
    "resume_upload": "200 resumed",
    "observe_default_reply": "404 1 1", "inspect_failure": "413 xrt.http.server 1",
    "stream_upload": "200 received 5", "default_route": "200 home\n404 missing",
    "listener_stats": "open 1 1\nclosed 1 0",
    "request_transport": "requests 1\nreceived 54\nwait errors 0",
    "listener_options": "worker 1",
    "retain_request": "GET 3",
    "retain_connection": "closed endpoint 0",
    "observe_connection": "closed endpoint 0 tls false",
    "relay_connection": "first 0\nsecond 0",
    "serve_worker_addresses": "127.0.0.1 worker-0\n127.0.0.2 worker-1",
    "serve_two_addresses": "127.0.0.1 public\n127.0.0.2 staff",
    "upgrade_echo": "101 hello", "upgrade_echo_tls": "101 secure hello",
    "abort_unknown_command": "101 aborted",
    "static_defaults": "/ 16 index.html\n/docs 2",
    "share_static_pool": "5 206 ead",
    "serve_shared_site": "200 ready",
    "serve_static_site": "200 ready", "open_site_index": "206 ead",
    "read_file_future": "bcd", "send_file_over_loopback": "200 ready",
    "submit_file_reply": "200 ready",
    "read_root_range": "4 3456",
    "adopt_file_body": "10 01 78",
    "open_static_file": "6 cde", "compress_reply": "gzip 200", "build_range_reply": "206 234",
    "select_virtual_host": "api 1 fallback 0", "serve_virtual_host_tls": "200 blue",
    "configure_event_reply": "200 sensors\nready",
    "send_prepared_response": "request 1 body bytes 3\nrequest 2 body bytes 3",
    "send_response_range": "206 234",
    "send_response_parts": "200 hello", "send_server_events": "update 17 ready",
    "static_path": "icons/blue sky.svg", "static_buffer": "app.js",
    "static_range": "206 2 4 3", "static_response": "bytes 2-4/10",
    "route_input": "invalid\nmiss\nmatch a%2Fb\nHEAD true",
    "route_values": "latest\nbook 1",
    "copy_route_parameter": "bytes 7\nescaped true",
    "route_parameters": "matched 7",
    "route_pattern": "lee a%2Fb/c", "route_index": "GET /books/latest 11",
    "route_budget": "limit 2\nlatest 10",
    "preview_routes": "latest 11\nbook 10 parameters 1",
    "choose_response_storage": "ref take body",
    "inspect_peer": "peer 127.0.0.1",
    "abort_one_connection": "aborted ready stopped",
    "retry_file_body": "missing then ready",
    "serve_file_preview": "preview abc",
    "negotiate_reply": "gzip identity 406",
    "switch_virtual_host": "blue green default",
    "read_multipart_file": "parts 01 78",
    "route_methods": "GET\nHEAD\nPOST",
    "serve_over_loopback": "200 hello", "serve_https_over_loopback": "200 secure",
    "route_over_loopback": "200 blue", "route_https_over_loopback": "200 blue",
    "send_early_hints": "103 /app.css\n200 ready",
    "check_units_in_middleware": "400 unknown unit\n200 20 C\n200 68 F",
    "stream_upload_over_loopback": "200 streamed",
}


def check_precompiled_http(root, manifest, build):
    if build is None:
        raise ValueError("precompiled xhttp requires --xhttp-build pointing to its stage_xhttp_native build.json")
    package = root / "xhttp"
    report = json.loads(build.read_bytes())
    files = artifacts(package)
    adapter = package / "native/libxhttp_adapters.a"
    if ("native/libxhttp_adapters.a" not in manifest["links"] or list((package / "native").glob("*.c"))
            or sha256(adapter) != report["adapterArchiveSha256"]):
        raise ValueError("missing or stale precompiled xhttp adapters")
    # The dynamic adapter archive and the combined static archive must
    # both come from the build that compiled the current server adapter.
    expected = {
        "archiveSha256": files["static"], "imageSha256": files["dynamic"],
        "manifestSha256": package / "xlang.package.json",
        "variantManifestSha256": package / manifest["native"]["variants"]["static"],
        "upstreamSha256": package / "vendor/xhttp.h", "sdkSha256": root.parent / "include/xrt.h",
    }
    for key, path in expected.items():
        if sha256(path) != report[key]:
            raise ValueError(f"stale xhttp build input or artifact {path.name}")
    sdk = root.parent / "include/__xl_runtime"
    declarations = {name: sha256(sdk / name) for name in ("xrt_decl.h", "xruntime_decl.h")}
    if report["runtimeDeclarations"] != declarations:
        raise ValueError("xhttp adapter SDK declarations differ from the installed SDK")
    source = BINDINGS / "xhttp"
    current = json.loads((source / "xlang.package.json").read_bytes())["artifact"]["cSources"]
    adapters = {Path(name).name: sha256(source / name) for name in current if name != "native/xhttp.c"}
    if "server.c" not in adapters or report["adapterSources"] != adapters:
        raise ValueError("restage xhttp adapters from this checkout")


def check_server_adapters(root, xhttp_build=None):
    # The XRT headers and provider exports did not change when retained
    # requests gained cross-thread retirement. A stale adapter can run the
    # entire test and then spin while the JIT drains the exited Worker.
    manifest = json.loads((root / "xhttp/xlang.package.json").read_bytes())
    required = ["xhttp-server/" + path for path in ADAPTERS]
    if manifest["artifact"]["cSources"]:
        if "native/server.c" not in manifest["artifact"]["cSources"]:
            raise ValueError("the xhttp manifest does not compile its server adapter")
        required.append("xhttp/native/server.c")
    else:
        check_precompiled_http(root, manifest, xhttp_build)
    for relative in required:
        path = Path(relative)
        if (root / path).read_text(encoding="utf-8") != (BINDINGS / path).read_text(encoding="utf-8"):
            raise ValueError(f"stale {path.as_posix()} in the candidate, restage {path.parts[0]} from this checkout")


CONTRACTS = {
    "address_contract": "xhttp-server IPv4 and IPv6 listener and connection values survive shutdown",
    "connection_control_contract": "xhttp-server endpoint scopes, off-worker resume, close and abort passed",
    "indexed_handoff": "xhttp-server indexed handoff and independent slot lifetime passed",
    "service_events_contract": "xhttp-server streaming, notices, fallback and callback scope passed",
    "service_events_failures": "xhttp-server event rollback, callback errors, body limits and reuse passed",
    "listener_options_contract": "xhttp-server listener defaults, native validation, retry and probe read passed",
    "endpoints_contract": "xhttp-server five endpoints over HTTP and TLS with direct, router and mux callbacks passed",
    "upgrade_contract": "xhttp-server tunnel rejection, handoff, buffered input and abort passed",
    "upgrade_tls_contract": "xhttp-server TLS tunnel survives HTTP drain and releases once",
    "site_contract": "xhttp-server static settings, ordered indexes and missing targets passed",
    "shared_site": "xhttp-server shared site, queued responses and stop passed",
    "shared_static_pool": "xhttp-server shared task pool, independent file and reply futures, cancellation and admission passed",
    "site_lifetime": "xhttp-server static open futures, pool credits and late site rejection passed",
    "file_future_contract":
        "xhttp-server file future results, missing paths, invalid ranges and cancellation passed",
    "respond_future_contract": "xhttp-server file Future handoff, rejection and fallback passed",
    "send_file_contract": "xhttp-server accepted full and partial file replies over loopback",
    "root_body": "xhttp-server rooted file bodies, failed adoption and retry passed",
    "file_source": "xhttp-server direct file source, ownership, failure retries and multipart passed",
    "file_contract": "xhttp-server file metadata, one-shot aliases, multipart and range reply passed",
    "file_failures": "xhttp-server file rollback, closed roots and task pool shutdown passed",
    "compress_contract": "xhttp-server identity, deflate, gzip, no-transform and retry passed",
    "prepared_contract": "xhttp-server static snapshots, length checks and negotiated loopback passed",
    "mux_contract": "xhttp-server pinned request, live Host swap and middleware order passed",
    "mux_failures": "xhttp-server mux limits, scoped lookup and middleware rollback passed",
    "dispatch_contract": "xhttp-server owned verb handlers, dispatch, reply and middleware failures passed",
    "network_contract": "xhttp-server network references, allocation retry and post-shutdown statistics passed",
    "wire_contract": "xhttp-server connection views, raw response transfers and informational replies passed",
    "event_reply_contract": "xhttp-server SSE reply fields, independent ownership and queue snapshot passed",
    "event_reply_allocations": "xhttp-server SSE pair creation and publication rollback passed",
    "event_reply_job": "xhttp-server deferred event stream limits and configuration retry passed",
    "sse_contract": "xhttp-server SSE comment, multiline event, queue limit and retry passed",
    "static_contract": "xhttp-server static path, conditions, ranges and response fields passed",
    "static_failures": "xhttp-server static path rollback, short buffers and visitor errors passed",
    "route_parameter_into": "xhttp-server parameter copy bounds, retry and lifetime passed",
    "route_input_contract": "xhttp-server invalid paths, capacity, method views and allocation retry passed",
    "route_values_contract": "xhttp-server typed route values, retry and release passed",
    "route_index_contract": "xhttp-server route templates, index, method selection and scoped reads passed",
    "scoped_index": "scoped route index, expiry, callback errors and allocation retry passed",
    "route_index_failures": "xhttp-server index rollback, output failures and close during visit passed",
    "route_events_contract":
    "xhttp-server route phases, body policies, pause, copied bytes and scoped views passed",
    "route_events_failures":
    "xhttp-server route callback failures, body limit, registration rollback and release passed",
    "service_contract": "xhttp-server keep-alive, request scope and shutdown passed",
    "service_failures": "xhttp-server start rollback, callback failure and abort passed",
    "router_contract": "xhttp-server router ownership, dispatch, scoped params and rollback passed",
    "service_tls_contract": "xhttp-server direct and routed HTTPS trust, selector lifetime and resumption passed",
    "service_tls_failures":
    "xhttp-server direct and routed HTTPS ALPN rejection, allocation rollback and handshake timeout passed",
}


def check(xl, out, source, timeout, *, xhttp_build=None, indexed_only=False):
    if not source:
        check_server_adapters(xl.parent / "extlibs", xhttp_build)
    case = "indexed_handoff"
    verify(xl, out, source, timeout,
           source_root=BINDINGS / "xhttp-server", peers=("xhttp", "xhttp-server"),
           contracts={case: CONTRACTS[case]} if indexed_only else CONTRACTS,
           examples={} if indexed_only else EXAMPLES, check_binding=not indexed_only)
    if not source:
        # A caught bounds error can leak into the exported function's error
        # scope even when main printed success. Check the caller's return value.
        verify_shared(xl, out / "shared-indexed", "xhttp-server", case, CONTRACTS[case])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", required=True, type=Path)
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("--xhttp-build", type=Path, help="stage_xhttp_native build.json for precompiled adapters")
    parser.add_argument("--source", action="store_true")
    parser.add_argument("--indexed-handoff", action="store_true",
                        help="only test connection slots and caught bounds errors, including installed shared consumers")
    parser.add_argument("--timeout", type=int, default=120)
    args = parser.parse_args()
    try:
        check(args.xl.resolve(), args.out.resolve(), args.source, args.timeout,
              xhttp_build=args.xhttp_build, indexed_only=args.indexed_handoff)
    except (OSError, ValueError, KeyError, RuntimeError, subprocess.TimeoutExpired) as error:
        parser.exit(1, f"xhttp-server verification failed: {error}\n")
    print(args.out / "report.json")


if __name__ == "__main__":
    main()
