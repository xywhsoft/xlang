"""Verify xhttp native choices with the real compiler and standalone loaders."""

import argparse
from contextlib import contextmanager
from functools import partial
import json
import os
from pathlib import Path
import shutil
from tempfile import TemporaryDirectory

from check_xhttp_url import CHUNKED_EXAMPLE_OUTPUT, PACKAGE
from check_xhttp_url import STREAM_EXAMPLES
from check_xjwt import binary_imports, run, sha256


ENGINE_NAMES = {"xl.dll", "xlc.dll", "libxl.so", "libxlc.so"}


@contextmanager
def workspace(parent):
    """Keep JIT writes, compiler scratch and copied providers private to one mode."""
    with TemporaryDirectory(dir=parent, prefix="xhttp-") as scratch:
        env = dict(os.environ, TEMP=scratch, TMP=scratch, TMPDIR=scratch)
        env.pop("XLANG_PACKAGE_PATH", None)
        env.pop("XLANG_SDK_ROOT", None)
        yield Path(scratch), env


def check(xl, out, timeout, selected=None):
    if out.exists():
        raise FileExistsError(out)
    out.parent.mkdir(parents=True, exist_ok=True)
    windows = os.name == "nt"
    package = xl.parent / "extlibs/xhttp"
    manifest = json.loads((package / "xlang.package.json").read_bytes())
    provider = (package / manifest["loadlibs"][0]).resolve()
    variant = package / manifest["native"]["variants"]["static"]
    static = json.loads(variant.read_bytes())
    archive = (variant.parent / static["links"][0]).resolve()
    if sha256(archive) != static["native"]["sha256"] or sha256(provider) != manifest["native"]["sha256"]:
        raise ValueError("the xhttp native artifacts differ from their manifests")
    adapters = (package / "native/libxhttp_adapters.a").resolve()
    products = [provider, archive]
    if not manifest["artifact"]["cSources"]:
        if adapters not in [(package / name).resolve() for name in manifest["links"]]:
            raise ValueError("the dynamic package has no adapter archive")
        if list((package / "native").glob("*.c")):
            raise ValueError("precompiled xhttp still ships adapter sources")
        if static["artifact"]["cSources"] != (["windows_static_stdio.c"] if windows else []):
            raise ValueError("unexpected static adapter sources")
        products.append(adapters)
    test = PACKAGE / "test"
    examples = package / "examples"
    includes = ["--inc-path", test, "--inc-path", package / "include"]
    execute = partial(run, timeout=timeout)
    engine = xl.parent / ("xlc.dll" if windows else "libxlc.so")
    with workspace(out.parent) as (directory, env):
        version = execute([xl, "--version"], directory, env)
    report = {"compiler": version, "xlSha256": sha256(xl),
              "compilerSha256": sha256(engine),
              "nativeArtifacts": {path.name: sha256(path) for path in products},
              "cases": {}}
    cases = {
        "request-text-contract": (test / "request_text_contract.xl", [], "xhttp request text and type rollback passed"),
        "request-text-owned": (test / "request_text_owned.xl", [test / "body_text_peer.c"], "xhttp request temporary text released"),
        "request-text": (examples / "request_text.xl", [], "retained bytes 7"),
        "body-text-contract": (test / "body_text_contract.xl", [], "xhttp body text passed"),
        "body-text-owned": (test / "body_text_owned.xl", [test / "body_text_peer.c"], "xhttp owned text released"),
        "text-body": (examples / "text_body.xl", [], "body bytes 15"),
        "body-transfer-contract": (test / "body_transfer_contract.xl", [], "xhttp replay readers, chunk lifetime and stream take rollback passed"),
        "wire-transfer-contract": (test / "wire_transfer_contract.xl", [], "xhttp request overlay, encoded replies and lease transfer rollback passed"),
        "body-repeat": (examples / "body_repeat.xl", [], "one line from five million bytes"),
        "body-builder": (examples / "body_builder.xl", [], "two separate bodies"),
        "stream-transfer": (examples / "stream_transfer.xl", [], "second batch accepted on retry"),
        "override-field": (examples / "override_field.xl", [], "one request in blue"),
        "encode-reply": (examples / "encode_reply.xl", [], "encoded five body bytes"),
        "send-wire-chunks": (examples / "send_wire_chunks.xl", [], "sent two owned chunks"),
        "query-append": (examples / "append_query_safely.xl", [], "bad escape 11\npage=1\naccepted 13 20"),
        "query-params-contract": (test / "query_params_contract.xl", [], "xhttp query parameter checks passed"),
        "query-fields": (examples / "query_fields.xl", [], "compact\nreverse\nformat=[]"),
        "query-snapshot": (examples / "query_snapshot.xl", [], "fruit=apple\nflag\ntag=\nfruit=pear"),
        "query-refresh": (examples / "refresh_query_snapshot.xl", [], "page 1\npage 2\nflag true"),
        "query-reader-at": (examples / "read_snapshot_at.xl", [], "alarm false note true\nraw 0 255\nid 17"),
        "query-reader-find": (examples / "find_snapshot_field.xl", [], "red\ngreen\npage 1"),
        "query-reader": (examples / "read_query_snapshot.xl", [], "weather\nflag true\ndata 0 255"),
        "query-reuse": (examples / "reuse_query_snapshot.xl", [], "2 true false\n1 false true"),
        "form-in-place": (examples / "form_in_place.xl", [], "space 32\nsample 2 0 255"),
        "form-codec-contract": (test / "query_and_form_contract.xl", [], "xhttp query and form codec checks passed"),
        "query-oom": (test / "url_allocation_failures.xl", [], "xhttp allocation failure checks passed"),
        "query-snapshot-contract": (test / "query_snapshot_contract.xl", [], "xhttp query snapshot checks passed"),
        "inspect-url": (examples / "inspect_url.xl", [], "https 443\nrelative false\ninvalid false"),
        "parser-options-contract": (test / "parser_options_contract.xl", [], "xhttp URL, origin, multipart probes and SSE reconfiguration passed"),
        "response-snapshot-contract": (test / "response_snapshot_contract.xl", [], "xhttp response snapshots, delivery, bounded headers and allocation rollback passed"),
        "url-effective-port": (examples / "url_effective_port.xl", [], "same origin on port 443"),
        "sse-options": (examples / "sse_options.xl", [], "new stream with retry 5500"),
        "response-snapshot": (examples / "response_snapshot.xl", [], "ready"),
        "cookie-write-contract": (test / "cookie_write_contract.xl", [], "xhttp cookie pairs, response iteration and attribute writers passed"),
        "header-values-contract": (test / "header_values_contract.xl", [], "xhttp bounded header snapshots, trailers and rollback passed"),
        "cookie-pairs": (examples / "cookie_pairs.xl", [], "two themes and a language"),
        "set-cookie-options": (examples / "set_cookie_options.xl", [], "preference with Display attribute"),
        "header-values": (examples / "header_values.xl", [], "two of three features"),
        "lists-contract": (test / "lists_contract.xl", [], "xhttp Link, Via and Forwarded readers, snapshots and decoding passed"),
        "lists-write-contract": (test / "lists_write_contract.xl", [], "xhttp header list write, build, growth and failure rollback passed"),
        "content-digest-contract": (test / "content_digest_contract.xl", [], "xhttp digest, preferences, repeated fields and SHA-2 vectors passed"),
        "content-digest": (examples / "content_digest.xl", [], "content digest verified"),
        "link-next": (examples / "link_next.xl", [], "next page resolved"),
        "via-hops": (examples / "via_hops.xl", [], "proxy-a to proxy-b"),
        "forwarded-hops": (examples / "forwarded_hops.xl", [], "two forwarded hops"),
        "header-list-writer": (examples / "header_list_writer.xl", [], "Link, Forwarded and Via written"),
        "structured-contract": (test / "structured_contract.xl", [], "xhttp structured fields, maps, snapshots and decoders passed"),
        "structured-write-contract": (test / "structured_write_contract.xl", [], "xhttp structured writers, growth, invalid states and retry passed"),
        "status-contract": (test / "status_contract.xl", [], "xhttp cache and proxy status diagnostics and alias encoding passed"),
        "structured-dictionary": (examples / "structured_dictionary.xl", [], "level=3, ready"),
        "structured-write": (examples / "structured_write.xl", [], "structured dictionary written"),
        "status-hops": (examples / "status_hops.xl", [], "edge ttl=60, origin 304, proxy h2"),
        "proxy-aliases": (examples / "proxy_aliases.xl", [], "comma,name.example"),
        "priority": (test / "priority_contract.xl", [], "xhttp priority defaults, overlay, repeated lines and writer passed"),
        "response-media": (test / "response_media_contract.xl", [], "xhttp response media type ownership, diagnostics and retry passed"),
        "update-priority": (examples / "update_priority.xl", [], "u=1, i"),
        "content-type": (examples / "response_content_type.xl", [], "application json"),
        "headers-language": (test / "headers_language_contract.xl", [], "xhttp owned headers and language negotiation passed"),
        "headers-oom": (test / "headers_allocation_failures.xl", [], "xhttp header and language allocation failure checks passed"),
        "assemble-headers": (examples / "assemble_response_headers.xl", [],
                             "Content-Type: text/plain\nSet-Cookie: theme=light\nSet-Cookie: compact=1"),
        "choose-language": (examples / "choose_response_language.xl", [],
                            "Content-Language: zh-Hant\nVary: Accept-Language"),
        "media-accept": (test / "media_accept_contract.xl", [], "xhttp MIME and Accept media negotiation passed"),
        "media-oom": (test / "media_allocation_failures.xl", [], "xhttp media allocation failure and range rollback passed"),
        "inspect-mime": (examples / "inspect_mime_type.xl", [], "application/json\njson"),
        "choose-media": (examples / "choose_response_media_type.xl", [],
                         "Content-Type: application/json\nVary: Accept"),
        "body": (test / "body_contract.xl", [], "xhttp body ownership, reading and composition passed"),
        "body-oom": (test / "body_allocation_failures.xl", [], "xhttp body allocation failure and rollback passed"),
        "body-async": (test / "body_async_contract.xl", [test / "body_async_peer.c"],
                       "xhttp body async readiness, cancellation and source errors passed"),
        "read-body": (examples / "read_body_in_chunks.xl", [], "tea\npot\n6"),
        "compose-body": (examples / "compose_a_response_body.xl", [], "Hello, xlang!"),
        "body-source": (test / "body_source_contract.xl", [], "xhttp generated body replay, single use and independent chunk leases passed"),
        "body-source-errors": (test / "body_source_failures.xl", [], "xhttp body source diagnostics, limits and abandoned responses passed"),
        "body-source-oom": (test / "body_source_allocations.xl", [], "xhttp generated body creation, open and read allocation rollback passed"),
        "body-source-reentry": (test / "body_source_reentry.xl", [], "xhttp body source rejected recursive reads and aliased output slots"),
        "generate-body": (examples / "generate_body.xl", [], "A\nB\nA"),
        "replay-slices": (examples / "replay_body_slices.xl", [], "4100\n410042\n42"),
        "body-fill": (test / "body_fill_contract.xl", [], "xhttp exact body fill, rollback and cursor expiry passed"),
        "body-fill-oom": (test / "body_fill_allocations.xl", [], "xhttp body fill allocation rollback passed"),
        "resume-fill": (examples / "resume_body_fill.xl", [], "72010d0a\n72020d0a"),
        "build-record": (examples / "build_a_binary_record.xl", [], "413a0007ff"),
        "body-stream": (test / "body_stream_contract.xl", [], "xhttp body stream backpressure, failure and ownership passed"),
        "body-stream-oom": (test / "body_stream_allocation_failures.xl", [],
                            "xhttp body stream construction and write rollback passed"),
        "produce-stream": (examples / "produce_streamed_body.xl", [], "hello\nstream"),
        "wait-stream-capacity": (examples / "wait_for_body_stream_capacity.xl", [], "first\nnext"),
        "body-coding": (test / "body_coding_contract.xl", [], "xhttp body coding formats, header order and async readiness passed"),
        "body-coding-limits": (test / "body_coding_limits.xl", [], "xhttp body coding limits and stable failures passed"),
        "body-coding-oom": (test / "body_coding_allocation_failures.xl", [],
                            "xhttp body coding allocation rollback and heap balance passed"),
        "gzip-body": (examples / "gzip_a_body.xl", [], "gzip body ready"),
        "decode-content-encoding": (examples / "decode_content_encoding.xl", [], "hello from HTTP"),
        "encoding": (test / "encoding_contract.xl", [], "xhttp encoding negotiation, ordered planning and buffer bounds passed"),
        "encoding-oom": (test / "encoding_allocation_failures.xl", [], "xhttp encoding token publication rollback and heap balance passed"),
        "choose-response-encoding": (examples / "choose_response_encoding.xl", [], "Content-Encoding: gzip\nVary: Accept-Encoding"),
        "inspect-content-encodings": (examples / "inspect_content_encodings.xl", [], "gzip\ndeflate\nbr\n1"),
        "request": (test / "request_contract.xl", [], "xhttp request URL, header limits and ownership passed"),
        "request-parameters": (test / "request_parameters_contract.xl", [], "xhttp request query and urlencoded form passed"),
        "request-oom": (test / "request_allocation_failures.xl", [], "xhttp request allocation rollback and heap balance passed"),
        "edit-request-fields": (examples / "edit_request_fields.xl", [], "2 1\nready"),
        "build-client-request": (examples / "build_client_request.xl", [], "POST /items\napplication/json"),
        "build-form-request": (examples / "build_form_request.xl", [], "/search?lang=zh-CN\nq=green+tea"),
        "request-plan": (test / "request_plan_contract.xl", [], "xhttp HTTP/1 target forms, snapshots and framing validation passed"),
        "request-trailers": (test / "request_trailers_contract.xl", [], "xhttp HTTP/1 TE and frozen chunked trailers passed"),
        "request-plan-oom": (test / "request_plan_allocation_failures.xl", [], "xhttp HTTP/1 preparation rollback and heap balance passed"),
        "prepare-http1-request": (examples / "prepare_http1_request.xl", [],
                                  "POST /items HTTP/1.1\nHost: example.test\nContent-Length: 3"),
        "prepare-chunked-request": (examples / "prepare_chunked_request.xl", [], CHUNKED_EXAMPLE_OUTPUT),
        "exchange": (test / "exchange_contract.xl", [],
                     "xhttp HTTP/1 exchange short writes, trailers and response lifetime passed"),
        "exchange-oom": (test / "exchange_allocation_failures.xl", [],
                         "xhttp HTTP/1 exchange allocation failure and ownership publication passed"),
        "exchange-loopback": (examples / "exchange_over_loopback_tcp.xl", [], "200 tea"),
        "exchange-continue": (examples / "wait_for_continue.xl", [],
                              "continue 204 body bytes 3\ntimeout 204 body bytes 3\nrefused 417 body bytes 0"),
        "cookie-fields": (test / "cookie_contract.xl", [], "xhttp Cookie fields and owned Set-Cookie parsing passed"),
        "inspect-cookie": (examples / "inspect_set_cookie.xl", [], "theme dark 600"),
        "cache-fields": (test / "cache_fields_contract.xl", [], "xhttp Cache-Control, date units and freshness passed"),
        "cache-field-oom": (test / "cache_field_allocation_failures.xl", [],
                            "xhttp cache directive publication failure and ownership passed"),
        "measure-cached-response-age": (examples / "measure_cached_response_age.xl", [],
                                        "age (seconds) 17\nlifetime (milliseconds) 60000"),
        "vary-forward": (test / "vary_forward_contract.xl", [], "xhttp Vary fields and forwarding decisions passed"),
        "vary-forward-rollback": (test / "vary_forward_failures.xl", [],
                                  "xhttp Vary publication and forwarding buffer rollback passed"),
        "vary-dimensions": (examples / "inspect_vary_dimensions.xl", [], "Accept-Language\nAccept-Encoding"),
        "forward-options": (examples / "prepare_forwarded_options.xl", [],
                            "Accept application/json\nMax-Forwards 3"),
        "validators": (test / "validators_contract.xl", [], "xhttp entity tags and precondition decisions passed"),
        "validator-oom": (test / "validators_failures.xl", [], "xhttp entity tag allocation and short-write rollback passed"),
        "compare-tags": (examples / "compare_entity_tags.xl", [], "cache validator W/\"revision-7\"\nweak match only"),
        "conditional-request": (examples / "evaluate_conditional_request.xl", [], "GET 304\nPUT 412"),
        "origin": (test / "origin_contract.xl", [], "xhttp Origin address, cursor and canonical writer passed"),
        "origin-rollback": (test / "origin_failures.xl", [], "xhttp Origin cursor and list writer rollback passed"),
        "derive-origin": (examples / "derive_origin_from_url.xl", [], "https://app.example"),
        "read-origin-header": (examples / "read_request_origin.xl", [], "same origin https://app.example"),
        "range": (test / "range_contract.xl", [], "xhttp byte range resolution and multipart framing passed"),
        "range-rollback": (test / "range_failures.xl", [], "xhttp range allocation and short-write rollback passed"),
        "single-range-example": (examples / "apply_byte_range.xl", [], "206 Content-Range bytes 3-9/10"),
        "multipart-range-example": (examples / "build_multipart_ranges.xl", [], "multipart parts 2"),
        "auth-fields": (test / "auth_fields_contract.xl", [], "xhttp authentication fields and extended values passed"),
        "auth-fields-rollback": (test / "auth_fields_failures.xl", [], "xhttp auth and extended value allocation and short-write rollback passed"),
        "authentication-challenges": (examples / "read_authentication_challenges.xl", [], "Digest images, archive\nBasic images"),
        "extended-filename": (examples / "encode_extended_filename.xl", [], "UTF-8'en'caf%C3%A9.txt"),
        "digest-wire": (test / "digest_wire_contract.xl", [], "xhttp Digest challenge, credentials and authentication info passed"),
        "digest-wire-rollback": (test / "digest_wire_failures.xl", [], "xhttp Digest short writes, malformed inputs and slice lifetime passed"),
        "digest-challenge": (examples / "read_digest_challenge.xl", [], "SHA-256 catalog"),
        "digest-extended-username": (examples / "read_digest_extended_username.xl", [], "extended username, nonce count 10"),
        "digest-authentication-info": (examples / "write_digest_authentication_info.xl", [], "nextnonce=\"server-next\""),
        "auth-schemes": (test / "auth_schemes_contract.xl", [], "xhttp Basic and Bearer wire contracts passed"),
        "auth-schemes-rollback": (test / "auth_schemes_failures.xl", [], "xhttp Basic and Bearer rollback and borrowing passed"),
        "basic-credentials": (examples / "write_basic_credentials.xl", [], "Basic round trip: example-reader"),
        "bearer-credentials": (examples / "read_bearer_credentials.xl", [], "Bearer token syntax accepted"),
        "bearer-challenge": (examples / "read_bearer_challenge.xl", [], "invalid_token (token expired)"),
        "client-auth": (test / "client_auth_contract.xl", [], "xhttp client authentication headers and cursors passed"),
        "client-auth-rollback": (test / "client_auth_failures.xl", [], "xhttp client authentication rollback, cursor and ownership passed"),
        "client-auth-request": (examples / "set_client_authentication.xl", [], "origin: Basic, proxy: Bearer"),
        "client-auth-challenges": (examples / "read_client_challenges.xl", [], "catalog, proxy"),
        "client-auth-digest-info": (examples / "read_client_digest_info.xl", [], "nextnonce: sample-next"),
        "server-core": (test / "server_core_contract.xl", [], "xhttp server request, reply and response state passed"),
        "server-core-rollback": (test / "server_core_failures.xl", [], "xhttp server partial counts, failures and lifetime passed"),
        "server-request-example": (examples / "parse_http1_server_request.xl", [], "POST /catalog tea"),
        "server-reply-example": (examples / "build_http1_server_reply.xl", [], "200 tea"),
        "server-tcp-example": (examples / "serve_http1_over_loopback.xl", [], "server 200 tea"),
        "server-auth": (test / "server_auth_contract.xl", [], "xhttp server authentication fields and lifetimes passed"),
        "server-auth-rollback": (test / "server_auth_failures.xl", [], "xhttp server authentication sizing, rollback and errors passed"),
        "server-basic-auth-example": (examples / "read_server_basic_auth.xl", [], "Basic user reader"),
        "server-auth-challenges-example": (examples / "build_server_auth_challenges.xl", [], "Basic realm=\"catalog\", charset=\"UTF-8\"\nBearer realm=\"catalog\""),
        "server-auth-tcp-example": (examples / "challenge_over_loopback_tcp.xl", [], "401 Bearer catalog"),
        "server-request-fields": (test / "server_fields_contract.xl", [], "xhttp server request fields, forms and lifetimes passed"),
        "server-request-fields-rollback": (test / "server_fields_failures.xl", [], "xhttp server request fields offsets, errors and allocation rollback passed"),
        "server-query-example": (examples / "read_server_query_params.xl", [], "tag tea coffee"),
        "server-cookies-example": (examples / "read_server_cookies.xl", [], "theme dark\nmode compact"),
        "server-form-tcp-example": (examples / "handle_server_form_over_loopback.xl", [], "form 200 black tea"),
        "multipart": (test / "multipart_contract.xl", [], "xhttp multipart writers, offsets, streaming and disposition passed"),
        "form-data": (test / "form_data_contract.xl", [], "xhttp form data ownership and client/server round trips passed"),
        "multipart-failures": (test / "multipart_failures.xl", [], "xhttp multipart diagnostics, short buffers and allocation rollback passed"),
        "multipart-form-example": (examples / "parse_multipart_form.xl", [], "2\ntea\ncoffee"),
        "multipart-stream-example": (examples / "read_multipart_stream.xl", [], "drink\ntea"),
        "multipart-request-example": (examples / "write_multipart_request.xl", [], "/readings\nmultipart/form-data true"),
        "multipart-draft-example": (examples / "edit_upload_draft.xl", [], "draft 5 fields\nupload data.bin 3"),
        "sse-retry": (test / "sse_retry_contract.xl", [], "xhttp Retry-After and SSE wire, parser and HTTP contracts passed"),
        "sse-retry-oom": (test / "sse_retry_failures.xl", [], "xhttp SSE parser, publication and Retry-After allocation rollback passed"),
        "read-retry-after": (examples / "read_retry_after.xl", [], STREAM_EXAMPLES["read_retry_after"]),
        "read-sse-in-chunks": (examples / "read_sse_in_chunks.xl", [], STREAM_EXAMPLES["read_sse_in_chunks"]),
        "host-contract": (test / "native_binding_contract.xl", [test / "native_binding_peer.c"],
                          "xhttp ABI refusal and intact resident allocator passed"),
    }
    if selected and set(selected) - cases.keys():
        raise ValueError(f"unknown xhttp cases {set(selected) - cases.keys()}")
    for name, (source, helpers, expected) in cases.items():
        if selected and name not in selected:
            continue
        case = {"jit": {}, "standalone": {}}
        report["cases"][name] = case
        for mode in ("auto", "dynamic"):
            with workspace(out.parent) as (directory, env):
                case["jit"][mode] = execute([xl, "run", source, *helpers, *includes, "--native-linkage", mode],
                                            directory, env, expected)
        modes = ("dynamic",) if name == "host-contract" else ("auto", "static", "dynamic")
        for mode in modes:
            with workspace(out.parent) as (directory, env):
                binary = directory / ("check.exe" if windows else "check")
                inputs = directory / "inputs.json"
                execute([xl, "build", source, *helpers, *includes, "--native-linkage", mode,
                         "--input-report", inputs, "-o", binary], directory, env)
                compiled = json.loads(inputs.read_bytes())
                dependency = provider if mode == "dynamic" else archive
                if not compiled["complete"] or compiled.get("XLANG_PACKAGE_PATH") or not any(
                        Path(item["path"]).resolve() == dependency and item.get("sha256", "").lower() == sha256(dependency)
                        for item in compiled["files"]):
                    raise ValueError(f"{name} {mode} did not use the matched xhttp artifact")
                if adapters in products:
                    files = {Path(entry["path"]).resolve(): entry.get("sha256", "").lower()
                             for entry in compiled["files"]}
                    if (mode == "dynamic") != (adapters in files) or (
                            mode == "dynamic" and files[adapters] != sha256(adapters)):
                        raise ValueError(f"{name} {mode} selected an incorrect adapter archive")
                    if any(p.suffix == ".c" and p.parent == (package / "native").resolve() for p in files):
                        raise ValueError(f"{name} {mode} recompiled xhttp adapters")
                imports = binary_imports(binary, directory, env, execute)
                if ENGINE_NAMES.intersection(item.lower() for item in imports) or (provider.name in imports) != (mode == "dynamic"):
                    raise ValueError(f"{name} {mode} has unexpected imports {imports}")
                if mode == "dynamic":
                    shutil.copy2(provider, directory / provider.name)
                    if not windows:
                        env["LD_LIBRARY_PATH"] = str(directory)
                case["standalone"][mode] = {"inputsSha256": sha256(inputs), "binarySha256": sha256(binary),
                                            "imports": imports, "stdout": execute([binary], directory, env, expected)}
        print(f"xhttp {name} qualified", flush=True)
    if (report["xlSha256"] != sha256(xl) or report["compilerSha256"] != sha256(engine)
            or any(report["nativeArtifacts"][path.name] != sha256(path) for path in products)):
        raise ValueError("compiler or xhttp package changed during qualification")
    report["fullSuite"] = len(report["cases"]) == len(cases)
    out.mkdir()
    (out / "report.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", required=True, type=Path)
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("--timeout", type=int, default=120)
    parser.add_argument("--case", action="append", help="qualify only the named case (repeatable)")
    args = parser.parse_args()
    check(args.xl.resolve(), args.out.resolve(), args.timeout, args.case)


if __name__ == "__main__":
    main()
