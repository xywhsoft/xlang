"""Verify the optional session reader attached to a single owned TCP session."""


def session_reader(items):
    return {name: rows for name, rows in items.items() if "if defined(XSSH_FEATURE_SESSION_READER)" in rows[0]["guards"]}


def reader_methods(table):
    records = {
        "xsshsessionreaderstate": "",
        "xsshsessionreader": "xnetbuf Plain, xnetbuf HostKey, xsshsessiontcp* Session, xnetbuf* Input, "
                              "xnetwspan PlainSpan, xnetwspan HostKeySpan, xsshpacketneed Need, size_t HostKeyOldSize, "
                              "size_t HostKeySize, xsshsessionreaderstate State, uint32 Guard",
    }
    if (records != {name: ", ".join(row.get("fieldDeclarations", [])) for name, (row,) in session_reader(table["records"]).items()}
            or session_reader(table["macros"])):
        raise ValueError("review session reader fields and constants")
    tags = {name: int(row["declaration"].split()[-1].rstrip("u"))
            for name, (row,) in session_reader(table["enumerators"]).items()}
    lines = []
    mapping = {}
    for op, signature in [
        ("Init", "func readerInit() as bool"),
        ("Clear", "func readerClear() as bool"),
        ("Session", "func readerRekeyRequest() as bool"),
        ("SessionConst", "func readerPhase() as c_uint"),
        ("State", "get readerState() as c_uint"),
        ("Prepare", "@c_outputs(-1,2) func readerPrepare(c_double timerSeconds) as (c_int, SessionTcpPacket)"),
        ("Commit", "@c_outputs(-1,2) func readerCommit(c_double timerSeconds) as (c_int, c_uint)"),
        ("Abort", "func readerAbort() as c_int"),
        ("HostKey", '@c_span(0,"void*","size_t") @c_outputs(-1,3) func readerHostKey(Buffer output) as (c_int, c_size)'),
    ]:
        symbol = "xl6SshSessionReader" + op
        line = f'extern "{symbol}" @no_raise ' + signature
        lines.append("    " + line)
        mapping["xrtSshSessionReader" + op] = dict(owner="SessionTcp", symbol=symbol, direct=False, overloads=[line])
    if set(mapping) != set(session_reader(table["functions"])):
        raise ValueError("review SSH session reader API")
    return lines, mapping, tags


def check_reader(check):
    check("xl6SshSessionReaderInit", "self->reading || !self->bridge.route.ready || self->value.Session.Failed",
          "self->value.Transport.ReadPending", "xrtSshSessionReaderInit(&self->reader, NULL, &self->value)")
    check("readerBusy", "self->reading && self->reader.State != XSSH_SESSION_READER_IDLE")
    check("wipeReaderPlain", "reader->Plain.Reserved && reader->PlainSpan.Data",
          "reader->Need.PlainSize <= reader->PlainSpan.Size", "xrtSecureZero(reader->PlainSpan.Data, reader->Need.PlainSize)")
    check("Clear", "if (self->reading)", "wipeReaderPlain(self);", "xrtSshSessionReaderClear(&self->reader)",
          "self->reading = false;", "xrtSshSessionTcpClear(&self->value)")
    check("xl6SshSessionReaderClear", "!self->reading || readerBusy(self) || xrtNetBufSize(&self->reader.HostKey)",
          "xrtSshSessionReaderClear(&self->reader)", "self->reading = false;")
    check("xl6SshSessionReaderState", "xrtSshSessionReaderState(&self->reader)")
    check("xl6SshSessionReaderSession", "xrtSshSessionReaderSession(&self->reader)", "session == &self->value",
          "!readerBusy(self) && xl6SshSessionTcpTransport(self)")
    check("xl6SshSessionReaderSessionConst", "xrtSshSessionReaderSessionConst(&self->reader)",
          "session ? xrtSshSessionTcpPhase(session) : XSSH_SESSION_FAILED")
    check("xl6SshSessionReaderHostKey", "!self->reading || self->value.Session.Failed", "self->reader.State != XSSH_SESSION_READER_IDLE",
          "self->reader.State != XSSH_SESSION_READER_READY", "xrtSshSessionReaderHostKey(&self->reader)", "*size = host.Size;",
          "host.Size > capacity", "memcpy(data, host.Data, host.Size)")
    check("ReadPrepare", "self->reading || !self->bridge.route.ready")
    for op in ("ReadCommit", "ReadAbort"):
        check(op, "if (readerBusy(self)) return XSSH_ERROR_STATE;")
    check("CopyInput", "if (readerBusy(self))", "self->reader.State != XSSH_SESSION_READER_READY",
          "plain = self->reader.PlainSpan.Data;", "used = self->reader.Need.PlainSize;")
    abort = "xl6SshSessionReaderAbort(self)"
    check("xl6SshSessionReaderPrepare", "!self->reading || self->value.Session.Failed",
          "self->value.Transport.ReadPending == XSSH_TRANSPORT_TCP_PENDING_IDENTIFICATION",
          "xrtSshSessionReaderPrepare(&self->reader, &self->input, timer, &value)", "xl6SshReadStatus(code, clean)",
          "if (code != XSSH_OK) return code;", "base = self->reader.PlainSpan.Data;", "if (!self->reader.Need.PlainSize)",
          "front.Size < self->value.Transport.ReadSize", abort, "base = front.Data;",
          "xl6SshOffsets(&value.Transport, base)", "xl6SshSessionProject(&self->bridge, base, &value.Session, &packet->Session)",
          abort, "*packet = (XL6SshSessionTcpPacket){0};")
    check("xl6SshSessionReaderAbort", "if (!readerBusy(self)) return XSSH_ERROR_STATE;", "wipeReaderPlain(self);",
          "xrtSshSessionReaderAbort(&self->reader)")
    check("xl6SshSessionReaderCommit", "*decision = XSSH_REKEY_NONE;", "!(timer >= 0.0 && timer <= DBL_MAX)",
          "self->reader.State != XSSH_SESSION_READER_READY", "wipeReaderPlain(self);",
          "xrtSshSessionReaderCommit(&self->reader, timer, &next)", "*decision = next;")
