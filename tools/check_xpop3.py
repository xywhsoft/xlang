"""Audit POP3 session and wire mappings and exercise the XMail dependency through real packages."""

import re

from check_xhttp_client import BINDINGS
import check_xmail_wire as protocol
import check_xpop3_session as session

PACKAGE = BINDINGS / "xpop3"
PEERS = ("xmail", "xpop3")
CONTRACTS = {
    "session_config": "xpop3 configuration limits and allocation-free auth validation passed",
    "session_ownership": "xpop3 reply ownership, binary text and allocation rollback passed",
    "session_wire": "xpop3 loopback state, login, replies and mailbox passed",
    "session_failures": "xpop3 cancellation, auth policy, sink and byte limits passed",
    "session_tls": "xpop3 verified TLS, AUTH rejection and retry passed",
    "session_stls": "xpop3 STLS reissued CAPA and replaced pre-upgrade capabilities",
    "wire_write": "xpop3 caller buffer, wire limits and retry passed",
    "wire_contract": "xpop3 line ranges, 64-bit counts and capability lookup passed",
    "wire_buffer": "xpop3 buffer borrows release on success and error",
    "wire_command": "xpop3 owned lines, binary arguments and 512-byte bound passed",
    "wire_failures": "xpop3 malformed lines, integer overflow, UIDL bounds and retry passed",
    "wire_allocations": "xpop3 allocation-free reads and command failure recovery passed"
}
EXAMPLES = {
    "client_settings": "110 true",
    "auth_settings": "POP3 auth settings checked",
    "read_local_message": "1 23",
    "list_local_mailbox": "2 book-B 38",
    "preview_local_message": "3 .hello",
    "stream_local_message": "15 23 1",
    "reset_local_mailbox": "welcome 1 23",
    "cancel_local_auth": "cancelled unsupported",
    "write_command": "LIST 1\nLIST 2",
    "reply_line": "4 5",
    "mailbox_size": "12 4096",
    "capability_line": "4 3",
    "command_line": "LIST 2"
}
RECORDS = {"Reply": "ReplyView", "Stat": "Stat", "List": "ListView", "Uidl": "UidlView", "Capability": "CapabilityView"}


def wire(items):
    return {key: v for key, v in items.items() if "if defined(XPOP3_FEATURE_POP3)" in v[0]["guards"]}


def expected_api():
    for stem, result in RECORDS.items():
        for t in ("bytes", "Buffer", "string"):
            method = stem[0].lower() + stem[1:] + "Parse"
            yield stem + "Parse", f'@c_span(0,"const char*","size_t") @c_output(2,1) func {method}({t} line) as {result}'
    yield "Capability", "@c_text_view(0) func capability(string name) as c_uint"
    yield "SaslMechanism", "@c_text_view(0) func saslMechanism(string name) as c_uint"
    prefix = '@c_text_view(0) @c_span(1,"const char*","size_t") @c_output_'
    yield "Command", prefix + 'text(3,4,"char*","size_t","xrt",0,utf8) func command(string verb, string arguments="") as string'
    yield "Command", prefix + 'bytes(3,4,"char*","size_t","xrt",0) func command(string verb, bytes arguments) as bytes'
    yield "CommandWrite", '@c_text_view(0) @c_span(1,"const char*","size_t") @c_span(2,"void*","size_t") @c_output(6,1) func commandWrite(string verb, string arguments="", Buffer? output=null, xmail.WriteReport? report=null) as c_size'
    yield "CommandWrite", '@c_text_view(0) @c_span(1,"const char*","size_t") @c_span(2,"void*","size_t") @c_output(6,1) func commandWrite(string verb, bytes arguments, Buffer? output=null, xmail.WriteReport? report=null) as c_size'


def language_mapping(source, header, table):
    if not source.startswith("import xmail\n") or source.count("export class Pop3\n") != 1:
        raise ValueError("expected XMail initialization and Pop3 methods")
    expected = []
    mapping = {}
    for suffix, signature in expected_api():
        name = "xrtPop3" + suffix
        direct = suffix in ("Capability", "SaslMechanism")
        symbol = name if direct else "xl6Pop3" + suffix
        expected.append(f'    static extern "{symbol}" @header("xlang_xpop3.h") @no_raise {signature}')
        row = mapping.setdefault(name, {"direct": direct, "symbol": symbol, "overloads": []})
        row["overloads"].append(signature)
        if not direct:
            bodies = re.findall(rf"^static inline int {symbol}\([^{{]+\)\n\{{\n(.*?)^\}}", header, re.M | re.S)
            if len(bodies) != 1 or re.findall(r"\b(xrt\w+)\(", bodies[0]) != [name]:
                raise ValueError(f"unexpected native call for {symbol}")
            protocol.verify_writer(name, bodies[0])
    body = source.split("export class Pop3\n")[1]
    if [s for s in body.splitlines() if s.strip()] != [*expected, "end"]:
        raise ValueError("unexpected Pop3 signature or ownership mapping")
    if set(mapping) != wire(table["functions"]).keys():
        raise ValueError("POP3 wire coverage changed")
    values = re.findall(r"^export const c_uint (\w+) = (\d+)$", source, re.M)
    constants = {k: int(v) for k, v in values}
    if len(constants) != len(values) or constants.keys() != wire(table["macros"]).keys():
        raise ValueError("unexpected POP3 constants")
    return mapping, constants


def audit(xrt, sdk, out):
    return protocol.audit(xrt, sdk, out, PACKAGE, wire, language_mapping, session=session)


def check_installed(packages):
    protocol.check_installed(packages, PACKAGE, EXAMPLES, session=session)


if __name__ == "__main__":
    protocol.run_cli(__doc__, PACKAGE, audit, check_installed, CONTRACTS, EXAMPLES,
                     selection=session.check_selection)
