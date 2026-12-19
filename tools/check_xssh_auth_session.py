"""Check the SSH authentication session, borrowed packet fields and call boundaries."""

import re


def auth_session(items):
    return {name: rows for name, rows in items.items()
            if "if defined(XSSH_FEATURE_AUTH_SESSION)" in rows[0]["guards"]}


def render(table):
    tags = {name: int(row["declaration"].split()[-1]) for name, (row,) in auth_session(table["enumerators"]).items()}
    records = auth_session(table["records"])
    expected = ("xsshauthguard Budget, xsshauthguard PendingBudget, xsshauthrequest Request, xsshauthfailure Failure, "
                "xsshauthbanner Banner, xbytesview Method, uint64 WriteOrdinal, uint64 ReadOrdinal, xsshrole Role, "
                "xsshauthsessionphase Phase, xsshauthsessionevent Event, xsshauthsessionpacket WritePending, "
                "xsshauthsessionpacket ReadPending, bool Active, bool ServiceAccepted, bool ContinueAllowed, uint32 ObjectGuard")
    if (set(records) != {"xsshauthsession" + suffix for suffix in ("", "phase", "event", "packet")} or
            records["xsshauthsession"][0]["fieldDeclarations"] != expected.split(", ")):
        raise ValueError("review the XSSH auth session records and borrowed views")
    source = [f"export const c_uint {name} = {value}" for name, value in tags.items()]
    source.extend(['', 'extern "xl6SshAuthSessionDrop" @header("xlang_xssh_auth_session.h") @no_raise '
                   'func _dropAuthSession(AuthSession value)', '',
                   'export extern "XL6SshAuthSession*" class AuthSession @header("xlang_xssh_auth_session.h") '
                   '@lifetime("owned") @policy("xl6SshAuthSessionPolicy")', "    native point handle"])
    mapping = {}

    def method(op, signature, suffix=""):
        symbol = "xl6SshAuthSession" + op + suffix
        line = ("static " if op == "Init" else "") + f'extern "{symbol}" @no_raise ' + signature
        source.append("    " + line)
        mapping.setdefault("xrtSshAuthSession" + op, dict(owner="AuthSession", symbol=symbol,
                           direct=False, overloads=[]))["overloads"].append(line)

    method("Init", '@c_result("owned_view") @factory(1,0,_dropAuthSession) func init(c_uint role) as AuthSession')
    method("Clear", "func clear()")
    method("Begin", "@c_ref(1) func begin(TransportCore core, AuthGuardPolicy policy, c_double timerSeconds) as c_int")
    method("Begin", "func begin(TransportCore core, c_double timerSeconds) as c_int", "Default")
    method("Event", "func nextEvent() as c_uint")
    method("Budget", "@c_outputs(-1,1) func budget() as (c_int, AuthGuardState)")
    method("Check", "@c_outputs(-1,2) func check(c_double timerSeconds) as (c_int, c_uint)")
    for direction in ("write", "read"):
        op = direction.title()
        for kind in ("bytes", "Buffer"):
            for sliced in (False, True):
                attrs = '@c_span(1,"const void*","size_t")' + (" @c_ref(2)" if sliced else "")
                args = f"TransportCore core, {kind} input, " + ("WireRange range, " if sliced else "") + "c_double timerSeconds"
                result = "c_int"
                if direction == "read":
                    attrs += f" @c_outputs(-1,{6 if sliced else 5})"
                    result = "(c_int, c_uint)"
                method(op + "Prepare", f"{attrs} func {direction}Prepare({args}) as {result}", "" if sliced else "All")
        method(op + "Commit", f"func {direction}Commit(TransportCore core) as c_int")
        method(op + "Abort", f"func {direction}Abort() as c_int")
    for op in ("Request", "Failure", "Banner", "Method"):
        result = "WireRange" if op == "Method" else "Auth" + op
        method(op, f"@c_outputs(-1,1) func {op.lower()}() as (c_int, {result})")
    method("Fail", "func fail()")
    method("Complete", "func complete(TransportCore core) as bool")
    for op in ("Phase", "ReadPending", "WritePending"):
        source.append(f'    extern "xl6SshAuthSession{op}" @no_raise get {op[0].lower() + op[1:]}() as c_uint')
    source.extend(['    extern "xl6ForeignViewCloseV1" @no_raise @c_control(0) @c_result("bool_status") func close()', "end", ""])
    if set(mapping) != set(auth_session(table["functions"])):
        raise ValueError("review the XSSH auth session API")
    return "\n".join(source), mapping, tags


def auth_session_mapping(package, table):
    expected, mapping, tags = render(table)
    if expected != (package / "src/auth_session.xl").read_text(encoding="utf8"):
        raise ValueError("auth session lifetime or language interface")
    native = (package / "native/auth_session.c").read_text(encoding="utf8")
    header = (package / "include/xlang_xssh_auth_session.h").read_text(encoding="utf8")
    bodies = {name: " ".join(body.split()) for name, body in re.findall(
        r"^(?:static (?:inline )?)?\w+ (\w+)\([^;{]+\)\n\{\n(.*?)^\}", native + "\n" + header, re.M | re.S)}

    def check(op, *parts):
        name = op if op[0].islower() else "xl6SshAuthSession" + op
        body = bodies.get(name, "")
        for part in parts:
            if part not in body:
                raise ValueError("auth session adapter " + name + " missing " + part)
            body = body.split(part, 1)[1]

    if '.Destroy = destroyAuthSession, .DestroyUnadopted = destroyAuthSession' not in native:
        raise ValueError("auth session adoption policy")
    check("Init", "*output = NULL;", "if (!self) return -1;", "if (!xrtSshAuthSessionInit(&self->value, (xsshrole)role))",
          "xrtFree(self);", "xrtSetErrorKind(XERR_ARGUMENT);", "*output = self;")
    check("Drop", "xl6SshAuthSessionClear(self);", "xrtFree(self);")
    check("Clear", "xrtSshAuthSessionClear(&self->value);", "memset(&self->fields, 0, sizeof(self->fields));")
    check("destroyAuthSession", "xl6SshAuthSessionDrop(raw);")
    check("Begin", "xrtSshAuthSessionBegin(&self->value, &core->value, policy, timer)")
    check("BeginDefault", "xl6SshAuthSessionBegin(self, core, NULL, timer)")
    check("Event", "xrtSshAuthSessionEvent(&self->value)")
    check("Budget", "*budget = (xsshauthguard){0};", "xrtSshAuthSessionBudget(&self->value, budget)")
    check("Check", "result = XSSH_AUTH_GUARD_DISCONNECT;", "xrtSshAuthSessionCheck(&self->value, timer, &result)", "*decision = result;")
    bounded = "if (!xl6SshMessagePayload(data, length, range, &payload)) return XSSH_ERROR_ARGUMENT;"
    check("WritePrepare", bounded, "xrtSshAuthSessionWritePrepare(&self->value, &core->value, payload, timer)")
    check("ReadPrepare", "*packet = XSSH_AUTH_SESSION_PACKET_NONE;", bounded,
          "xrtSshAuthSessionReadPrepare(&self->value, &core->value, payload, timer, &kind)",
          "if (code != XSSH_OK) return code;", "code = projectIncoming(self, data, kind);",
          "self->value.Request = (xsshauthrequest){0};", "self->value.Failure = (xsshauthfailure){0};",
          "self->value.Banner = (xsshauthbanner){0};", "self->value.Method = (xbytesview){0};",
          "if (code != XSSH_OK) { xrtSshAuthSessionFail(&self->value); return code; }", "*packet = kind;")
    for op in ("Write", "Read"):
        tail = ", packet" if op == "Read" else ""
        check(op + "PrepareAll", f"xl6SshAuthSession{op}Prepare(self, core, data, length, NULL, timer{tail})")
    for op, fields in (("Request", ["User", "Service", "Method", "Fields"]), ("Failure", ["Methods"]),
                       ("Banner", ["Message", "Language"]), ("Method", [""])):
        label = "XSSH_AUTH_SESSION_PACKET_" + op.upper()
        check(op, f"if (self->value.ReadPending != {label}) return XSSH_ERROR_STATE;", f"*result = self->fields.{op.lower()};")
        sections = [f"case {label}:", f"xrtSshAuthSession{op}(&self->value, &value);", "if (code != XSSH_OK) return code;"]
        for key in fields:
            suffix = "." + key if key else ""
            sections.append(f"self->fields.{op.lower()}{suffix} = xl6SshMessageRange(data, value{suffix}.Data, value{suffix}.Size);")
        if op == "Failure":
            sections.append("self->fields.failure.PartialSuccess = value.PartialSuccess;")
        check("projectIncoming", *sections)
    for op in ("WriteCommit", "ReadCommit", "Complete"):
        check(op, f"return xrtSshAuthSession{op}(&self->value, &core->value);")
    for op in ("WriteAbort", "ReadAbort", "Fail"):
        check(op, f"xrtSshAuthSession{op}(&self->value);")
    for op in ("Phase", "ReadPending", "WritePending"):
        check(op, f"return self->value.{op};")
    return mapping, tags
