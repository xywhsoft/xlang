"""Verify xmail using a real compiler and standalone images."""

import argparse
import json
from pathlib import Path
import subprocess

from check_xhttp_client import BINDINGS, verify


CONTRACTS = {
    "part_body_into": "xmail part body copies, limits and lifetime passed",
    "header_value_into": "xmail header value copies, limits and lifetime passed",
    "message_info": "xmail offsets, empty fields, folds and limits passed",
    "network": "xmail network defaults, byte limits and closed owners passed",
    "write_report": "xmail report rollback, diagnostic, retry and close passed",
    "write_buffer": "xmail 22 buffer writers and parameter metadata passed",
    "content_contract": "xmail content passed",
             "content_failures": "xmail errors and allocation recovery passed",
             "fields_contract": "xmail fields, addresses, MIME parameters and wire passed",
             "message_contract": "xmail message, independent cursors and binary parts passed",
             "message_failures": "xmail malformed fields, limits, closure and allocation recovery passed",
             "tree_contract": "xmail owned MIME tree, metadata and child lifetimes passed",
             "tree_failures": "xmail MIME tree limits, malformed input and allocation recovery passed",
             "param_contract": "xmail parameter lookup, segments and lifetimes passed",
             "param_failures": "xmail parameter errors and allocation recovery passed",
             "compose_contract": "xmail whole message, generated fields, nested MIME and streamed bytes passed",
             "compose_failures": "xmail composition validation, pinned inputs and partial output passed",
             "compose_allocations": "xmail composition allocation recovery passed",
             "stream_contract": "xmail builder, multipart round trip and incremental dot stream passed",
             "stream_failures": "xmail stream callback errors, retry, reentry and close passed",
             "stream_allocations": "xmail stream callback allocation recovery passed"}
NATIVE_CONTROLS = {"write_controls": ("write_peer.c", "mail native write controls passed")}
EXAMPLES = {
    "reuse_header_buffer": "tag 0 bytes 5 first 103\ntag 1 bytes 3 first 114\nempty true missing true",
    "list_part_ranges": "bytes 3 first 116\nbytes 2 first 0",
    "copy_part_body": "note bytes 4\nbinary bytes 3 values 65 0 255",
    "locate_part": "attachment bytes 4 last byte 255",
    "inspect_multipart": "parts 2 body bytes 7",
    "inspect_message": "headers 2 tag bytes 6 body bytes 4",
    "roundtrip_text": "true\n1",
    "check_mail_settings": "mail write limit checked",
    "check_mail_tls": "TLS and STARTTLS settings checked",
    "retry_short_write": "QQ==",
    "reuse_attachment_buffer": "encoded 10 decoded 4",
    "write_filename": "café.txt sections 2",
    "compose_header": "Weekly report",
            "encode_attachment": "attachment bytes 4 encoded bytes 10",
            "convert_body": "café",
            "read_identity": "邮件 #42\nticket.42 example.org",
            "normalize_lines": "body bytes 9",
            "prepare_data": "message 57 wire 61",
            "select_fields": "text/plain\nutf-8",
            "read_parameter": "café.txt",
            "compose_message": "Hello", "compose_attachment": "sample.bin",
            "format_envelope": "Alice <alice@example.org>\nTue, 02 Jan 2024 03:04:05 +0800",
            "read_address_group": "mailboxes 2", "read_message": "decoded bytes 4", "read_multipart": "parts 2",
            "read_tree": "decoded bytes 10", "read_attachment": "attachment bytes 3", "limit_tree": "total parts 2",
            "build_message": "message bytes 23", "build_multipart": "parts 2", "write_dot_stream": "wire bytes 19"}


def check_installed(package):
    source = BINDINGS / "xmail"
    manifest = json.loads((source / "xlang.package.json").read_bytes())["artifact"]
    installed = json.loads((package / "xlang.package.json").read_bytes())["artifact"]
    if installed["xrtModules"] != manifest["xrtModules"]:
        raise ValueError("restage xmail with current XRT modules")
    if installed.get("cSourceGroups") != manifest["cSourceGroups"]:
        raise ValueError("restage xmail with current runtime symbols")
    for key in ("cSources", "xlSources"):
        if set(manifest[key]) - {"native/xmail.c"} - set(installed[key]):
            raise ValueError(f"restage xmail with current {key}")
    sources = [group["source"] for group in manifest["cSourceGroups"]]
    if (package / "native/static/xlang.package.json").exists():
        variant = package / "native/static"
        static = json.loads((variant / "xlang.package.json").read_bytes())["artifact"]
        expected = [dict(group, source=Path(group["source"]).name) for group in manifest["cSourceGroups"]]
        if static.get("cSourceGroups") != expected:
            raise ValueError("restage static xmail network selection")
        for path in sources:
            if (variant / Path(path).name).read_bytes() != (source / path).read_bytes():
                raise ValueError("restage static xmail network adapter")
    paths = [*sources, *manifest["xlSources"], *(name for name in manifest["cSources"] if name != "native/xmail.c"),
             *(p.relative_to(source) for p in sorted((source / "include").glob("*.h"))),
             "vendor/xmail.h", *(f"examples/{name}.xl" for name in EXAMPLES)]
    for path in paths:
        if (package / path).read_text(encoding="utf8") != (source / path).read_text(encoding="utf8"):
            raise ValueError(f"restage xmail before testing {path}")


def check_network_selection(out, case, source):
    """Use actual compiler input records, including the static submanifest."""
    needed = case in {"network", "check_mail_settings", "check_mail_tls"}
    for mode in (("source",) if source else ("auto", "static", "dynamic")):
        record = out / case / mode / "inputs.json"
        proof = json.loads(record.read_bytes())
        paths = [Path(row["path"]) for row in proof["files"]]
        selected = [p for p in paths if p.name == "network.c" and "xmail" in p.parts]
        if not proof["complete"] or len(selected) != int(needed):
            raise ValueError(f"unexpected mail network adapter selection for {record}: {selected}")
        if selected and selected[0].read_bytes() != (BINDINGS / "xmail/native/network.c").read_bytes():
            raise ValueError(f"stale mail network adapter for {record}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", required=True, type=Path)
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("--source", action="store_true")
    parser.add_argument("--timeout", type=int, default=180)
    args = parser.parse_args()
    try:
        if not args.source:
            check_installed(args.xl.resolve().parent / "extlibs/xmail")
        verify(args.xl.resolve(), args.out.resolve(), args.source, args.timeout, source_root=BINDINGS / "xmail",
               peers=("xmail",), contracts=CONTRACTS, examples=EXAMPLES, native_controls=NATIVE_CONTROLS)
        for case in [*CONTRACTS, *EXAMPLES]:
            check_network_selection(args.out.resolve(), case, args.source)
    except (OSError, ValueError, KeyError, RuntimeError, subprocess.TimeoutExpired) as error:
        parser.exit(1, f"xmail verification failed: {error}\n")
    print(args.out / "report.json")


if __name__ == "__main__":
    main()
