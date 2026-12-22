"""Audit SMTP mappings and exercise the XMail dependency through real packages."""

import re

from check_xhttp_client import BINDINGS
import check_xmail_wire as protocol
import check_xsmtp_session as session

PACKAGE = BINDINGS / "xsmtp"
PEERS = ("xmail", "xsmtp")
CONTRACTS = {
    "session_config": "xsmtp configuration limits and allocation-free auth validation passed",
    "session_ownership": "xsmtp reply ownership, binary text and allocation rollback passed",
    "session_wire": "xsmtp replies, DATA, BDAT, reset and release passed",
    "session_failures": "xsmtp cancellation, rejected banner, HELO fallback, auth policy and limits passed",
    "session_submit": "xsmtp submit, explicit envelope, Bcc and rejection recovery passed",
    "session_tls": "xsmtp verified TLS, AUTH rejection and retry passed",
    "session_starttls": "xsmtp STARTTLS reissued EHLO and replaced pre-upgrade capabilities",
    "wire_write": "xsmtp caller buffer, wire limits and retry passed",
    "wire_contract": "xsmtp paths, three-digit replies and state transitions passed",
    "wire_capabilities": "xsmtp capability spans, unknown entries and 64-bit size limits passed",
    "wire_buffer": "xsmtp buffer bounds, release on error and state reuse passed",
    "wire_command": "xsmtp owned lines, binary arguments and 512-byte bound passed",
    "wire_failures": "xsmtp continuation errors, limits, invalid spans and retry passed",
    "wire_allocations": "xsmtp allocation-free reads and command failure recovery passed"
}
EXAMPLES = {
    "client_settings": "25 100",
    "auth_settings": "SMTP auth settings checked",
    "send_local_message": "250 queued",
    "read_local_replies": "214 2 250",
    "stream_local_data": "250 queued",
    "chunk_local_data": "250 accepted",
    "submit_local_envelope": "queued redirected",
    "check_local_policy": "false 250",
    "cancel_local_auth": "334 501",
    "write_command": "wire bytes 18",
    "reply_line": "250 4 5",
    "reply_sequence": "250 2",
    "capabilities": "4096",
    "command_line": "EHLO example.org"
}


def wire(items):
    return {key: v for key, v in items.items() if "if defined(XSMTP_FEATURE_SMTP)" in v[0]["guards"]}


def expected_api():
    yield "PathValid", True, "@c_text_view(0) func pathValid(string path, bool allowEmpty) as bool"
    yield "PathValid", False, '@c_span(0,"const char*","size_t") func pathValid(bytes path, bool allowEmpty) as bool'
    yield "ReplyParserInit", False, "@c_output(0,1) func replyParserInit(c_size maxLines=0) as ReplyParser"
    parse = '@c_span(0,"const char*","size_t") @c_output(2,1)'
    update = '@c_ref(0) @c_span(1,"const char*","size_t")'
    for typ in ("bytes", "Buffer", "string"):
        yield "ReplyLineParse", False, f"{parse} func replyLineParse({typ} line) as ReplyLine"
    for typ in ("bytes", "Buffer", "string"):
        signature = f"func replyRead(ReplyParser parser, {typ} line) as (ReplyParser, ReplyLine)"
        yield "ReplyRead", False, f"{update} @c_outputs(3,4) @c_status(1) {signature}"
    for typ in ("bytes", "Buffer", "string"):
        yield "CapabilityParse", False, f"{parse} func capabilityParse({typ} text) as CapabilityView"
    for typ in ("bytes", "Buffer", "string"):
        args = f"CapabilityView value, {typ} source, uint64 capabilities, uint64 sizeLimit"
        yield "CapabilityAdd", False, f"{update} @c_outputs(5,6) @c_status(1) func capabilityAdd({args}) as (uint64, uint64)"
    yield "Capability", True, "@c_text_view(0) func capability(string name) as uint64"
    prefix = '@c_text_view(0) @c_span(1,"const char*","size_t") @c_output_'
    yield "Command", False, prefix + 'text(3,4,"char*","size_t","xrt",0,utf8) func command(string verb, string arguments="") as string'
    yield "Command", False, prefix + 'bytes(3,4,"char*","size_t","xrt",0) func command(string verb, bytes arguments) as bytes'
    yield "CommandWrite", False, '@c_text_view(0) @c_span(1,"const char*","size_t") @c_span(2,"void*","size_t") @c_output(6,1) func commandWrite(string verb, string arguments="", Buffer? output=null, xmail.WriteReport? report=null) as c_size'
    yield "CommandWrite", False, '@c_text_view(0) @c_span(1,"const char*","size_t") @c_span(2,"void*","size_t") @c_output(6,1) func commandWrite(string verb, bytes arguments, Buffer? output=null, xmail.WriteReport? report=null) as c_size'


def language_mapping(source, header, table):
    if not source.startswith("import xmail\n") or source.count("export class Smtp\n") != 1:
        raise ValueError("expected XMail initialization and Smtp methods")
    expected = []
    mapping = {}
    for suffix, direct, signature in expected_api():
        name = "xrtSmtp" + suffix
        symbol = name if direct else "xl6Smtp" + suffix
        expected.append(f'    static extern "{symbol}" @header("xlang_xsmtp.h") @no_raise {signature}')
        row = mapping.setdefault(name, {"overloads": []})
        row["overloads"].append({"direct": direct, "symbol": symbol, "signature": signature})
        if not direct:
            bodies = re.findall(rf"^static inline (?:int|bool) {symbol}\([^{{]+\)\n\{{\n(.*?)^\}}", header, re.M | re.S)
            if len(bodies) != 1 or re.findall(r"\b(xrt\w+)\(", bodies[0]) != [name]:
                raise ValueError(f"unexpected native call for {symbol}")
            protocol.verify_writer(name, bodies[0])
    body = source.split("export class Smtp\n")[1]
    if [s for s in body.splitlines() if s.strip()] != [*expected, "end"]:
        raise ValueError("unexpected SMTP signature or ownership mapping")
    if set(mapping) != wire(table["functions"]).keys():
        raise ValueError("SMTP wire coverage changed")
    values = re.findall(r"^export const (c_uint|uint64) (\w+) = (\d+)$", source, re.M)
    for typ, key, _ in values:
        if typ != ("uint64" if key.startswith("XSMTP_CAP_") else "c_uint"):
            raise ValueError(f"unexpected constant width for {key}")
    constants = {k: int(v) for _, k, v in values}
    if len(constants) != len(values) or constants.keys() != wire(table["macros"]).keys():
        raise ValueError("unexpected SMTP constants")
    return mapping, constants


def audit(xrt, sdk, out):
    return protocol.audit(xrt, sdk, out, PACKAGE, wire, language_mapping, session=session)


def check_installed(packages):
    protocol.check_installed(packages, PACKAGE, EXAMPLES, session=session)


if __name__ == "__main__":
    protocol.run_cli(__doc__, PACKAGE, audit, check_installed, CONTRACTS, EXAMPLES,
                     selection=session.check_selection)
