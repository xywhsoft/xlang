"""Check the pinned xhttp URL, query, form and parameter bindings."""

import argparse
from functools import partial
import json
import os
from pathlib import Path
import re
import subprocess

from check_xjwt import run, sha256


ROOT = Path(__file__).resolve().parents[1]
PACKAGE = ROOT / "lib/bindings/xhttp"
CHUNKED_EXAMPLE_OUTPUT = (
    "POST /upload HTTP/1.1\nHost: example.test\nTransfer-Encoding: chunked\n"
    "Trailer: X-Result\n\n\n0\nX-Result: ok"
)


STREAM_EXAMPLES = {"read_retry_after": "3000 ms", "read_sse_in_chunks": "reading temperature 7"}

URL_EXAMPLES = {
    "request_target.xl": "/search?q=tea",
    "resolve_reference.xl": "https://example.test/items?limit=2#notes\n/items?limit=2",
    "append_query_safely.xl": "bad escape 11\npage=1\naccepted 13 20",
    "match_query_fields.xl": "true false true\ntrue true",
    "query_values.xl": "sample 2 255\nflag\nempty\nsample 1 127",
    "query_buffer.xl": "value 4 2\nflag 4\nvalue 5 0\nvalue 4 3\nsaved 0 255",
    "refresh_query_snapshot.xl": "page 1\npage 2\nflag true",
    "read_snapshot_at.xl": "alarm false note true\nraw 0 255\nid 17",
    "find_snapshot_field.xl": "red\ngreen\npage 1",
    "read_query_snapshot.xl": "weather\nflag true\ndata 0 255",
    "reuse_query_snapshot.xl": "2 true false\n1 false true",
    "query_mixed_fields.xl": "hot tea\ndata bytes 2\npreview false",
    "query_fields.xl": "compact\nreverse\nformat=[]",
    "query_snapshot.xl": "fruit=apple\nflag\ntag=\nfruit=pear",
    "repeated_query_params.xl": "hot pot\ntag=tea&tag=hot+pot&flag&empty=&page=2",
    "form_in_place.xl": "space 32\nsample 2 0 255",
    "query_and_form_encoding.xl": "tag=hot%20pot&tag=tea%2Brice\ntag=hot+pot&tag=tea%2Brice",
    "repeated_form_values.xl": "tag=hot+tea&tag=tea%2Brice\nsecond tea+rice",
    "http_parameter_reference.xl": "../items?limit=2",
}

MESSAGE_EXAMPLES = {
    "body_repeat.xl": "one line from five million bytes",
    "body_builder.xl": "two separate bodies",
    "stream_transfer.xl": "second batch accepted on retry",
    "override_field.xl": "one request in blue",
    "encode_reply.xl": "encoded five body bytes",
    "send_wire_chunks.xl": "sent two owned chunks",
    "url_effective_port.xl": "same origin on port 443",
    "sse_options.xl": "new stream with retry 5500",
    "response_snapshot.xl": "ready",
    "cookie_pairs.xl": "two themes and a language",
    "set_cookie_options.xl": "preference with Display attribute",
    "header_values.xl": "two of three features",
    "content_digest.xl": "content digest verified",
    "link_next.xl": "next page resolved",
    "via_hops.xl": "proxy-a to proxy-b",
    "forwarded_hops.xl": "two forwarded hops",
    "header_list_writer.xl": "Link, Forwarded and Via written",
    "structured_dictionary.xl": "level=3, ready",
    "structured_write.xl": "structured dictionary written",
    "status_hops.xl": "edge ttl=60, origin 304, proxy h2",
    "proxy_aliases.xl": "comma,name.example",
    "update_priority.xl": "u=1, i",
    "response_content_type.xl": "application json",
    "assemble_response_headers.xl": "Content-Type: text/plain\nSet-Cookie: theme=light\nSet-Cookie: compact=1",
    "choose_response_language.xl": "Content-Language: zh-Hant\nVary: Accept-Language",
    "inspect_mime_type.xl": "application/json\njson",
    "choose_response_media_type.xl": "Content-Type: application/json\nVary: Accept",
    "read_body_in_chunks.xl": "tea\npot\n6",
    "compose_a_response_body.xl": "Hello, xlang!",
    "request_text.xl": "retained bytes 7",
    "text_body.xl": "body bytes 15",
    "resume_body_fill.xl": "72010d0a\n72020d0a",
    "generate_body.xl": "A\nB\nA",
    "replay_body_slices.xl": "4100\n410042\n42",
    "build_a_binary_record.xl": "413a0007ff",
    "produce_streamed_body.xl": "hello\nstream",
    "wait_for_body_stream_capacity.xl": "first\nnext",
    "gzip_a_body.xl": "gzip body ready",
    "decode_content_encoding.xl": "hello from HTTP",
    "choose_response_encoding.xl": "Content-Encoding: gzip\nVary: Accept-Encoding",
    "inspect_content_encodings.xl": "gzip\ndeflate\nbr\n1",
    "edit_request_fields.xl": "2 1\nready",
    "build_client_request.xl": "POST /items\napplication/json",
    "upload_sizes.xl": "2 files 5 bytes",
    "build_form_request.xl": "/search?lang=zh-CN\nq=green+tea",
    "prepare_http1_request.xl": "POST /items HTTP/1.1\nHost: example.test\nContent-Length: 3",
    "prepare_chunked_request.xl": CHUNKED_EXAMPLE_OUTPUT,
    "exchange_over_loopback_tcp.xl": "200 tea",
    "wait_for_continue.xl": "continue 204 body bytes 3\ntimeout 204 body bytes 3\nrefused 417 body bytes 0",
    "inspect_set_cookie.xl": "theme dark 600",
    "measure_cached_response_age.xl": "age (seconds) 17\nlifetime (milliseconds) 60000",
    "inspect_vary_dimensions.xl": "Accept-Language\nAccept-Encoding",
    "prepare_forwarded_options.xl": "Accept application/json\nMax-Forwards 3",
    "compare_entity_tags.xl": "cache validator W/\"revision-7\"\nweak match only",
    "evaluate_conditional_request.xl": "GET 304\nPUT 412",
    "derive_origin_from_url.xl": "https://app.example",
    "inspect_url.xl": "https 443\nrelative false\ninvalid false",
    "read_request_origin.xl": "same origin https://app.example",
    "apply_byte_range.xl": "206 Content-Range bytes 3-9/10",
    "build_multipart_ranges.xl": "multipart parts 2",
    "read_authentication_challenges.xl": "Digest images, archive\nBasic images",
    "encode_extended_filename.xl": "UTF-8'en'caf%C3%A9.txt",
    "read_digest_challenge.xl": "SHA-256 catalog",
    "read_digest_extended_username.xl": "extended username, nonce count 10",
    "write_digest_authentication_info.xl": "nextnonce=\"server-next\"",
    "write_basic_credentials.xl": "Basic round trip: example-reader",
    "read_bearer_credentials.xl": "Bearer token syntax accepted",
    "read_bearer_challenge.xl": "invalid_token (token expired)",
    "set_client_authentication.xl": "origin: Basic, proxy: Bearer",
    "read_client_challenges.xl": "catalog, proxy",
    "read_client_digest_info.xl": "nextnonce: sample-next",
    "parse_http1_server_request.xl": "POST /catalog tea",
    "build_http1_server_reply.xl": "200 tea",
    "serve_http1_over_loopback.xl": "server 200 tea",
    "read_server_basic_auth.xl": "Basic user reader",
    "build_server_auth_challenges.xl": "Basic realm=\"catalog\", charset=\"UTF-8\"\nBearer realm=\"catalog\"",
    "challenge_over_loopback_tcp.xl": "401 Bearer catalog",
    "read_server_query_params.xl": "tag tea coffee",
    "read_server_cookies.xl": "theme dark\nmode compact",
    "handle_server_form_over_loopback.xl": "form 200 black tea",
    "parse_multipart_form.xl": "2\ntea\ncoffee",
    "read_multipart_stream.xl": "drink\ntea",
    "write_multipart_request.xl": "/readings\nmultipart/form-data true",
    "edit_upload_draft.xl": "draft 5 fields\nupload data.bin 3",
}


def verify_multipart_constants(native, package):
    native_values = {}
    for name in ("xcontentdispositionflags", "xmultipartpartflags", "xmultipartvalidateflags",
                 "xmultiparterror", "xmultipartreadstatus", "xformdatapartflags", "xformdataerror"):
        match = re.search(rf"typedef enum {name} \{{([^}}]+)\}}", native)
        if match is None:
            raise ValueError(f"missing xhttp enum {name}")
        value = -1
        for entry in match.group(1).split(","):
            constant, assigned, literal = entry.strip().partition("=")
            value = int(literal.strip().removeprefix("UINT32_C(").removesuffix(")"), 0) if assigned else value + 1
            native_values[constant.strip()] = value
    boundary = re.search(r"^#define XMULTIPART_BOUNDARY_MAX (\d+)u$", native, re.M)
    if boundary is None:
        raise ValueError("missing native multipart boundary limit")
    native_values["XMULTIPART_BOUNDARY_MAX"] = int(boundary.group(1))
    declarations = {}
    for name in ("multipart", "form_data"):
        source = (package / f"src/{name}.xl").read_text(encoding="utf-8")
        declarations.update({constant: int(value) for constant, value in re.findall(
            r"^export const c_\w+ (X\w+) = (?:c_size\()?(-?\d+)\)?$", source, re.M)})
    if declarations != native_values:
        raise ValueError("multipart and FormData constants differ from the native declarations")
    return len(native_values)


def verify(xl, out, default_package, timeout=120):
    baseline = json.loads((ROOT / "dev/extlibs/xrt-integration/upstream.json").read_bytes())
    product = baseline["products"]["xhttp"]
    package = xl.parent / "extlibs/xhttp" if default_package else PACKAGE
    header = package / "vendor/xhttp.h"
    if sha256(header) != product["implementationHeader"]["sha256"]:
        raise ValueError("xhttp.h differs from the pinned implementation")
    if sha256(package / "vendor/LICENSE") != baseline["rootLicense"]["sha256"]:
        raise ValueError("the xhttp license differs from the upstream baseline")
    native = header.read_text(encoding="utf-8")
    constants = dict(re.findall(r"^#define X(URL_\w+)\s+UINT32_C\((0x[0-9A-Fa-f]+)\)", native, re.M))
    declarations = dict(re.findall(r"^export const int (URL_\w+) = (\d+)$",
                                   (package / "src/url.xl").read_text(encoding="utf-8"), re.M))
    if len(constants) != 10 or {name: int(value, 0) for name, value in constants.items()} != {
            name: int(value) for name, value in declarations.items()}:
        raise ValueError("the URL bit flags differ from the native declarations")
    query_flags = dict(re.findall(r"^#define (XQUERY_(?:HAS_VALUE|PARAMS_LENIENT_PERCENT))\s+UINT32_C\((0x[0-9A-Fa-f]+)\)",
                                  native, re.M))
    query_status = dict(re.findall(r"^\s*(XQUERY_NEXT_\w+)\s*=\s*(-?\d+)\b", native, re.M))
    query_constants = query_flags | query_status
    query_declarations = dict(re.findall(r"^export const c_(?:u?int) (XQUERY_\w+) = (-?\d+)$",
                                         (package / "src/query_params.xl").read_text(encoding="utf-8"), re.M))
    if len(query_constants) != 5 or {name: int(value, 0) for name, value in query_constants.items()} != {
            name: int(value) for name, value in query_declarations.items()}:
        raise ValueError("the QueryParams flags and iterator status differ from the native declarations")
    form_constants = dict(re.findall(r"^\s*(XFORM_FIND_\w+)\s*=\s*(-?\d+)\b", native, re.M))
    form_declarations = dict(re.findall(r"^export const c_int (XFORM_FIND_\w+) = (-?\d+)$",
                                        (package / "src/form.xl").read_text(encoding="utf-8"), re.M))
    if len(form_constants) != 3 or form_constants != form_declarations:
        raise ValueError("the form search status differs from the native declarations")
    host_header = xl.parent / "include/xrt_decl.h"
    host = host_header.read_text(encoding="utf-8")
    param_constants = dict(re.findall(r"^\s*(XHTTP_(?:NEXT|PARAM)_\w+)\s*=\s*(-?(?:0x[0-9a-fA-F]+|\d+))\b", host, re.M))
    param_declarations = dict(re.findall(r"^export const c_(?:u?int) (XHTTP_\w+) = (-?\d+)$",
                                         (package / "src/parameter.xl").read_text(encoding="utf-8"), re.M))
    if len(param_constants) != 6 or {name: int(value, 0) for name, value in param_constants.items()} != {
            name: int(value) for name, value in param_declarations.items()}:
        raise ValueError("the HTTP parameter flags and read status differ from the resident XRT declarations")
    multipart_constants = verify_multipart_constants(native, package)

    out.mkdir(parents=True, exist_ok=False)
    base_env = dict(os.environ)
    base_env.pop("XLANG_PACKAGE_PATH", None)
    package_env = base_env if default_package else dict(base_env, XLANG_PACKAGE_PATH=str(PACKAGE.parent))
    runtime_names = ("xl.dll", "xlc.dll") if os.name == "nt" else ("libxl.so", "libxlc.so")
    run_command = partial(run, timeout=timeout)
    evidence = {
        "upstreamRevision": baseline["revision"],
        "version": run_command([xl, "--version"], out, base_env),
        "toolchainSha256": {path.name: sha256(path) for path in [xl, *(xl.parent / name for name in runtime_names)]},
        "hostDeclarationSha256": sha256(host_header),
        "checkedConstants": len(constants) + len(query_constants) + len(form_constants) + len(param_constants) + multipart_constants,
        "defaultPackage": str(package) if default_package else None,
        "cases": {},
    }
    for name, expected in contract_cases().items():
        source = PACKAGE / "test" / f"{name}.xl"
        run_command([xl, "check", source], out, package_env, "ok")
        run_command([xl, "run", source], out, package_env, expected)
        deploy = out / name
        deploy.mkdir()
        binary = deploy / ("check.exe" if os.name == "nt" else "check")
        report = out / f"{name}-input.json"
        run_command([xl, "build", source, "-o", binary, "--input-report", report], out, package_env)
        inputs = json.loads(report.read_bytes())
        files = {Path(entry["path"]).resolve() for entry in inputs["files"]}
        if (not inputs["complete"] or not {package / "xlang.package.json", header}.issubset(files)
                or (default_package and inputs.get("XLANG_PACKAGE_PATH"))):
            raise ValueError(f"{name} did not build with the pinned xhttp package")
        run_command([binary], deploy, base_env, expected)
        evidence["cases"][name] = {
            "passed": ["check", "JIT", "standalone AOT"],
            "inputReportSha256": sha256(report),
            "aotSha256": sha256(binary),
        }
        print(f"{name}: check, JIT and standalone AOT passed", flush=True)

    examples = URL_EXAMPLES
    for name, expected in examples.items():
        run_command([xl, "run", package / "examples" / name], out, package_env, expected)
    evidence["examples"] = list(examples)
    new_examples = MESSAGE_EXAMPLES
    evidence["standaloneExamples"] = {}
    for name, expected in new_examples.items():
        source = package / "examples" / name
        run_command([xl, "run", source], out, package_env, expected)
        deploy = out / source.stem
        deploy.mkdir()
        binary = deploy / ("example.exe" if os.name == "nt" else "example")
        report = deploy / "inputs.json"
        run_command([xl, "build", source, "-o", binary, "--input-report", report], out, package_env)
        inputs = json.loads(report.read_bytes())
        files = {Path(entry["path"]).resolve() for entry in inputs["files"]}
        if not inputs["complete"] or not {package / "xlang.package.json", header}.issubset(files):
            raise ValueError(f"{name} did not build with the pinned xhttp package")
        run_command([binary], deploy, base_env, expected)
        evidence["standaloneExamples"][name] = {"inputReportSha256": sha256(report), "aotSha256": sha256(binary)}
    return evidence


def contract_cases():
    """Self-contained JIT and standalone checks shared with the native call counter."""
    return {
        "sse_retry_contract": "xhttp Retry-After and SSE wire, parser and HTTP contracts passed",
        "sse_retry_failures": "xhttp SSE parser, publication and Retry-After allocation rollback passed",
        "client_auth_loopback": "xhttp client authentication over loopback passed",
        "body_transfer_contract": "xhttp replay readers, chunk lifetime and stream take rollback passed",
        "wire_transfer_contract": "xhttp request overlay, encoded replies and lease transfer rollback passed",
        "parser_options_contract": "xhttp URL, origin, multipart probes and SSE reconfiguration passed",
        "response_snapshot_contract": "xhttp response snapshots, delivery, bounded headers and allocation rollback passed",
        "cookie_write_contract": "xhttp cookie pairs, response iteration and attribute writers passed",
        "header_values_contract": "xhttp bounded header snapshots, trailers and rollback passed",
        "lists_contract": "xhttp Link, Via and Forwarded readers, snapshots and decoding passed",
        "lists_write_contract": "xhttp header list write, build, growth and failure rollback passed",
        "content_digest_contract": "xhttp digest, preferences, repeated fields and SHA-2 vectors passed",
        "structured_contract": "xhttp structured fields, maps, snapshots and decoders passed",
        "structured_write_contract": "xhttp structured writers, growth, invalid states and retry passed",
        "status_contract": "xhttp cache and proxy status diagnostics and alias encoding passed",
        "priority_contract": "xhttp priority defaults, overlay, repeated lines and writer passed",
        "response_media_contract": "xhttp response media type ownership, diagnostics and retry passed",
        "url_contract": "xhttp URL contract checks passed",
        "query_snapshot_contract": "xhttp query snapshot checks passed",
        "query_params_contract": "xhttp query parameter checks passed",
        "query_and_form_contract": "xhttp query and form codec checks passed",
        "http_parameter_contract": "xhttp HTTP parameter checks passed",
        "url_allocation_failures": "xhttp allocation failure checks passed",
        "headers_language_contract": "xhttp owned headers and language negotiation passed",
        "headers_allocation_failures": "xhttp header and language allocation failure checks passed",
        "media_accept_contract": "xhttp MIME and Accept media negotiation passed",
        "media_allocation_failures": "xhttp media allocation failure and range rollback passed",
        "body_contract": "xhttp body ownership, reading and composition passed",
        "body_allocation_failures": "xhttp body allocation failure and rollback passed",
        "request_text_contract": "xhttp request text and type rollback passed",
        "body_text_contract": "xhttp body text passed",
        "body_source_contract": "xhttp generated body replay, single use and independent chunk leases passed",
        "body_source_failures": "xhttp body source diagnostics, limits and abandoned responses passed",
        "body_source_allocations": "xhttp generated body creation, open and read allocation rollback passed",
        "body_source_reentry": "xhttp body source rejected recursive reads and aliased output slots",
        "body_fill_contract": "xhttp exact body fill, rollback and cursor expiry passed",
        "body_fill_allocations": "xhttp body fill allocation rollback passed",
        "body_stream_contract": "xhttp body stream backpressure, failure and ownership passed",
        "body_stream_allocation_failures": "xhttp body stream construction and write rollback passed",
        "body_coding_contract": "xhttp body coding formats, header order and async readiness passed",
        "body_coding_limits": "xhttp body coding limits and stable failures passed",
        "body_coding_allocation_failures": "xhttp body coding allocation rollback and heap balance passed",
        "encoding_contract": "xhttp encoding negotiation, ordered planning and buffer bounds passed",
        "encoding_allocation_failures": "xhttp encoding token publication rollback and heap balance passed",
        "request_contract": "xhttp request URL, header limits and ownership passed",
        "request_parameters_contract": "xhttp request query and urlencoded form passed",
        "request_allocation_failures": "xhttp request allocation rollback and heap balance passed",
        "request_plan_contract": "xhttp HTTP/1 target forms, snapshots and framing validation passed",
        "request_trailers_contract": "xhttp HTTP/1 TE and frozen chunked trailers passed",
        "request_plan_allocation_failures": "xhttp HTTP/1 preparation rollback and heap balance passed",
        "exchange_contract": "xhttp HTTP/1 exchange short writes, trailers and response lifetime passed",
        "exchange_allocation_failures": "xhttp HTTP/1 exchange allocation failure and ownership publication passed",
        "cookie_contract": "xhttp Cookie fields and owned Set-Cookie parsing passed",
        "cache_fields_contract": "xhttp Cache-Control, date units and freshness passed",
        "cache_field_allocation_failures": "xhttp cache directive publication failure and ownership passed",
        "vary_forward_contract": "xhttp Vary fields and forwarding decisions passed",
        "vary_forward_failures": "xhttp Vary publication and forwarding buffer rollback passed",
        "validators_contract": "xhttp entity tags and precondition decisions passed",
        "validators_failures": "xhttp entity tag allocation and short-write rollback passed",
        "origin_contract": "xhttp Origin address, cursor and canonical writer passed",
        "origin_failures": "xhttp Origin cursor and list writer rollback passed",
        "range_contract": "xhttp byte range resolution and multipart framing passed",
        "range_failures": "xhttp range allocation and short-write rollback passed",
        "auth_fields_contract": "xhttp authentication fields and extended values passed",
        "auth_fields_failures": "xhttp auth and extended value allocation and short-write rollback passed",
        "digest_wire_contract": "xhttp Digest challenge, credentials and authentication info passed",
        "digest_wire_failures": "xhttp Digest short writes, malformed inputs and slice lifetime passed",
        "auth_schemes_contract": "xhttp Basic and Bearer wire contracts passed",
        "auth_schemes_failures": "xhttp Basic and Bearer rollback and borrowing passed",
        "client_auth_contract": "xhttp client authentication headers and cursors passed",
        "client_auth_failures": "xhttp client authentication rollback, cursor and ownership passed",
        "server_core_contract": "xhttp server request, reply and response state passed",
        "server_core_failures": "xhttp server partial counts, failures and lifetime passed",
        "server_auth_contract": "xhttp server authentication fields and lifetimes passed",
        "server_auth_failures": "xhttp server authentication sizing, rollback and errors passed",
        "server_fields_contract": "xhttp server request fields, forms and lifetimes passed",
        "server_fields_failures": "xhttp server request fields offsets, errors and allocation rollback passed",
        "multipart_contract": "xhttp multipart writers, offsets, streaming and disposition passed",
        "form_data_contract": "xhttp form data ownership and client/server round trips passed",
        "multipart_failures": "xhttp multipart diagnostics, short buffers and allocation rollback passed",
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--default-package", action="store_true", help="use extlibs/xhttp next to the compiler")
    parser.add_argument("--timeout", type=int, default=120, help="maximum seconds per compiler or test command")
    args = parser.parse_args()
    if args.timeout <= 0:
        parser.error("--timeout must be positive")
    try:
        out = args.out.resolve()
        result = verify(args.xl.resolve(), out, args.default_package, args.timeout)
        (out / "checks.json").write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
        print(out / "checks.json")
    except (OSError, ValueError, KeyError, RuntimeError, subprocess.TimeoutExpired) as error:
        parser.exit(1, f"xhttp verification failed: {error}\n")


if __name__ == "__main__":
    main()
