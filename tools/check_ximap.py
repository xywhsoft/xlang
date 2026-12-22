"""Audit IMAP mappings and exercise the XMail dependency through real packages."""

import re

from check_xhttp_client import BINDINGS
import check_xmail_wire as protocol
import check_ximap_session as session

PACKAGE = BINDINGS / "ximap"
PEERS = ("xmail", "ximap")
CONTRACTS = {
    "wire_write": "ximap caller buffers, checked slices and string kinds passed",
    "wire_contract": "ximap atom and sequence limits, reply kinds and status fields passed",
    "wire_metadata": "ximap literal, code and number optional views and integer boundaries passed",
    "wire_capabilities": "ximap all 31 capability flags, atom traversal and repeated end passed",
    "wire_buffer": "ximap buffer release, truncated cursor rejection and retry passed",
    "wire_command": "ximap owned quoted text and binary commands with exact limits passed",
    "wire_failures": "ximap syntax and range diagnostics with unchanged cursor passed",
    "wire_allocations": "ximap allocation-free reads and quote and command failure recovery passed",
    "data_contract": "ximap data values, nesting, escapes, NIL and binary markers passed",
    "data_mailbox": "ximap LIST, flags, STATUS pairs and unknown extensions passed",
    "data_search": "ximap SEARCH IDs, MODSEQ and unexpanded ESEARCH sets passed",
    "data_fetch": "ximap FETCH continuation across literal and zero-size binary data passed",
    "body_contract": "ximap text body, optional fields, 64-bit sizes and parameters passed",
    "body_nested": "ximap multipart children, nested messages, NIL parameters and repeated end passed",
    "data_failures": "ximap malformed data, invalid offsets, continuation rollback and retry passed",
    "body_failures": "ximap invalid bodies, child and parameter cursor bounds and retry passed",
    "data_allocations": "ximap allocation-free data and body reads with reusable buffers passed",
    "session_compress": "ximap COMPRESS DEFLATE negotiation and compressed command passed",
    "session_summary": "ximap summaries preserve status, literal lengths and completion without response bytes",
    "session_config": "ximap configuration limits and allocation-free auth validation passed",
    "session_failures": "ximap cancellation, APPEND size, sink and byte limits passed",
    "session_mailbox": "ximap mailbox metadata, UID commands and IDLE updates passed",
    "session_message": "ximap body bytes, stream, MIME tree and binary APPEND passed",
    "session_ownership": "ximap reply ownership, binary text and allocation rollback passed",
    "session_starttls": "ximap STARTTLS reissued CAPABILITY and replaced pre-upgrade capabilities",
    "session_tls": "ximap verified TLS, AUTH rejection and retry passed",
    "session_wire": "ximap commands, continuations, saved event bytes and split literals passed"
}
EXAMPLES = {
    "write_command": "A1 SELECT \"Tea \\\"A\\\"\"",
    "unquote_mailbox": "Tea \"A\"",
    "reply_line": "2 6 4",
    "message_count": "23",
    "literal_marker": "12 6",
    "capabilities": "IMAP4rev1\nIDLE\nMOVE",
    "command_line": "A1 SELECT \"Project Notes\"",
    "data_values": "NIL\n0\n42",
    "mailbox_status": "MESSAGES 9\nUNSEEN 2",
    "search_results": "1:2000000",
    "fetch_fragments": "7 3 42",
    "body_parameters": "20 2\nCHARSET UTF-8",
    "multipart": "5 1\n12 2",
    "client_settings": "143 8192",
    "read_local_message": "1 1",
    "append_local_message": "42 9",
    "watch_local_mailbox": "1 2",
    "inspect_local_status": "10 10 true",
    "list_local_mailboxes": "INBOX 3",
    "manage_local_mailboxes": "Archive removed",
    "search_local_flags": "9 \\Seen blue",
    "organize_local_messages": "3 organized",
    "read_local_literal": "4 0",
    "stream_local_header": "15 15",
    "append_local_literal": "2048 9",
    "refresh_local_session": "true A00000004",
    "exchange_local_parts": "2 3",
    "search_local_parts": "* SEARCH 1 3",
    "compress_local_session": "A00000003 OK compressed"
}


def wire(items):
    guards = {f"if defined(XIMAP_FEATURE_{module})" for module in ("IMAP", "IMAP_DATA", "IMAP_BODY")}
    return {key: v for key, v in items.items() if guards.intersection(v[0]["guards"])}


def expected_api():
    span = '@c_span(0,"const char*","size_t")'
    for name, result in (("AtomValid", "bool"), ("SequenceSetValid", "bool"), ("Capability", "uint64")):
        method = name[0].lower() + name[1:]
        yield name, True, f"@c_text_view(0) func {method}(string text) as {result}"
        yield name, False, f"{span} func {method}(bytes text) as {result}"
    inputs = ("bytes", "Buffer", "string")
    for typ in inputs:
        yield "ResponseParse", False, f"{span} @c_output(2,1) func responseParse({typ} text) as ResponseView"
    for name in ("Literal", "Code", "Number"):
        for typ in inputs:
            signature = f"func {name.lower()}Parse({typ} text) as (c_int, {name}View)"
            yield name + "Parse", False, f"{span} @c_outputs(2,3) @c_status(0) {signature}"
    for typ in inputs:
        yield "AtomCursorInit", False, f"{span} @c_output(2,1) func atomCursorInit({typ} text) as AtomCursor"
    cursor = '@c_ref(0) @c_span(1,"const char*","size_t") @c_outputs(3,4,5) @c_status(0)'
    for typ in inputs:
        yield "AtomNext", False, f"{cursor} func atomNext(AtomCursor cursor, {typ} text) as (c_int, AtomCursor, ByteRange)"
    yield "Quote", False, span + ' @c_output_text(2,3,"char*","size_t","xrt",0,utf8) func quote(string text) as string'
    yield "Quote", False, span + ' @c_output_bytes(2,3,"char*","size_t","xrt",0) func quote(bytes text) as bytes'
    command = '@c_text_view(0) @c_text_view(1) @c_span(2,"const char*","size_t") @c_output_'
    yield "Command", False, (command + 'text(5,6,"char*","size_t","xrt",0,utf8) func command('
                             'string tag, string verb, string arguments="", c_size maxLine=0) as string')
    yield "Command", False, (command + 'bytes(5,6,"char*","size_t","xrt",0) func command('
                             'string tag, string verb, bytes arguments, c_size maxLine=0) as bytes')
    for name, result, state in (
        ("DataCursorInit", "DataCursor", None),
        ("DataNext", "DataView", "DataCursor"),
        ("ListParse", "ListView", None),
        ("FlagCursorInit", "FlagCursor", None),
        ("FlagNext", "ByteRange", "FlagCursor"),
        ("StatusParse", "MailboxStatusView", None),
        ("StatusCursorInit", "StatusCursor", "MailboxStatusView"),
        ("StatusNext", "StatusItem", "StatusCursor"),
        ("SearchCursorInit", "SearchCursor", None),
        ("SearchNext", "SearchItem", "SearchCursor"),
        ("ESearchParse", "ESearchView", None),
        ("ESearchCursorInit", "ESearchCursor", "ESearchView"),
        ("ESearchNext", "ESearchItem", "ESearchCursor"),
        ("FetchParse", "FetchView", None),
        ("FetchCursorInit", "FetchCursor", "FetchView"),
        ("FetchCursorContinue", "FetchCursor", "FetchCursor"),
        ("FetchNext", "FetchItem", "FetchCursor"),
        ("BodyParse", "BodyView", None),
        ("BodyChildCursorInit", "BodyCursor", "BodyView"),
        ("BodyChildNext", "BodyView", "BodyCursor"),
        ("BodyParamCursorInit", "BodyParamCursor", "DataView"),
        ("BodyParamNext", "BodyParam", "BodyParamCursor"),
    ):
        method = name[0].lower() + name[1:]
        for typ in inputs:
            if state is None:
                signature = f"{span} @c_output(2,1) func {method}({typ} text) as {result}"
            else:
                args = f"{state} state, {typ} text"
                borrow = '@c_ref(0) @c_span(1,"const char*","size_t")'
                if name.endswith("Next"):
                    signature = f"{cursor} func {method}({args}) as (c_int, {state}, {result})"
                else:
                    signature = f"{borrow} @c_output(3,1) func {method}({args}) as {result}"
            yield name, False, signature
    yield "CommandWrite", False, '@c_text_view(0) @c_text_view(1) @c_span(2,"const char*","size_t") @c_span(4,"void*","size_t") @c_output(8,1) func commandWrite(string tag, string verb, string arguments="", c_size maxLine=0, Buffer? output=null, xmail.WriteReport? report=null) as c_size'
    yield "CommandWrite", False, '@c_text_view(0) @c_text_view(1) @c_span(2,"const char*","size_t") @c_span(4,"void*","size_t") @c_output(8,1) func commandWrite(string tag, string verb, bytes arguments, c_size maxLine=0, Buffer? output=null, xmail.WriteReport? report=null) as c_size'
    yield "QuoteWrite", False, '@c_span(0,"const char*","size_t") @c_span(1,"void*","size_t") @c_output(5,1) func quoteWrite(string text, Buffer? output=null, xmail.WriteReport? report=null) as c_size'
    yield "QuoteWrite", False, '@c_span(0,"const char*","size_t") @c_span(1,"void*","size_t") @c_output(5,1) func quoteWrite(bytes text, Buffer? output=null, xmail.WriteReport? report=null) as c_size'
    yield "StringWrite", False, '@c_ref(0) @c_span(1,"const char*","size_t") @c_span(2,"void*","size_t") @c_output(6,1) func stringWrite(DataView value, bytes text, Buffer? output=null, xmail.WriteReport? report=null) as c_size'
    yield "StringWrite", False, '@c_ref(0) @c_span(1,"const char*","size_t") @c_span(2,"void*","size_t") @c_output(6,1) func stringWrite(DataView value, Buffer text, Buffer? output=null, xmail.WriteReport? report=null) as c_size'
    yield "StringWrite", False, '@c_ref(0) @c_span(1,"const char*","size_t") @c_span(2,"void*","size_t") @c_output(6,1) func stringWrite(DataView value, string text, Buffer? output=null, xmail.WriteReport? report=null) as c_size'


def language_mapping(source, header, table):
    if not source.startswith("import xmail\n") or source.count("export class Imap\n") != 1:
        raise ValueError("expected XMail initialization and Imap methods")
    expected = []
    mapping = {}
    for suffix, direct, signature in expected_api():
        name = "xrtImap" + suffix
        symbol = name if direct else "xl6Imap" + suffix
        expected.append(f'    static extern "{symbol}" @header("xlang_ximap.h") @no_raise {signature}')
        row = mapping.setdefault(name, {"overloads": []})
        row["overloads"].append({"direct": direct, "symbol": symbol, "signature": signature})
        if not direct:
            bodies = re.findall(rf"^static inline (?:int|bool|uint64) {symbol}\([^{{]+\)\n\{{\n(.*?)^\}}", header, re.M | re.S)
            if len(bodies) != 1 or re.findall(r"\b(xrt\w+)\(", bodies[0]) != [name]:
                raise ValueError(f"unexpected native call for {symbol}")
            protocol.verify_writer(name, bodies[0])
    body = source.split("export class Imap\n")[1]
    if [s for s in body.splitlines() if s.strip()] != [*expected, "end"]:
        raise ValueError("unexpected IMAP signature or ownership mapping")
    if set(mapping) != wire(table["functions"]).keys():
        raise ValueError("IMAP wire coverage changed")
    values = re.findall(r"^export const (c_uint|uint64|c_int) (\w+) = (\d+)$", source, re.M)
    enums = wire(table["enumerators"])
    for typ, key, _ in values:
        if typ != ("c_int" if key in enums else "uint64" if key.startswith("XIMAP_CAP_") else "c_uint"):
            raise ValueError(f"unexpected constant width for {key}")
    constants = {k: int(v) for _, k, v in values}
    if len(constants) != len(values) or constants.keys() != wire(table["macros"]).keys() | enums.keys():
        raise ValueError("unexpected IMAP constants")
    return mapping, constants


def audit(xrt, sdk, out):
    return protocol.audit(xrt, sdk, out, PACKAGE, wire, language_mapping, session=session)


def check_installed(packages):
    protocol.check_installed(packages, PACKAGE, EXAMPLES, session=session)


if __name__ == "__main__":
    protocol.run_cli(__doc__, PACKAGE, audit, check_installed, CONTRACTS, EXAMPLES,
                     selection=session.check_selection)
