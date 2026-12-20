"""Check client state, temporary authentication inputs and retained reader views."""

import json


def client_core(items):
    sections = {"if defined(XSSH_FEATURE_CLIENT_CORE)", "if defined(XSSH_FEATURE_CLIENT_AUTH_ED25519)"}
    return {name: rows for name, rows in items.items() if sections.intersection(rows[0]["guards"])}


def client_methods(table):
    records = {
        "xsshclienthostdecision": "",
        "xsshclienthost": "xbytesview Key, xsshkexnegotiation Negotiation",
        "xsshclientauth": "xstrview User, xstrview Methods, xbytesview SessionId, uint32 Attempts, bool PartialSuccess",
        "xsshclientcoreconfig": "xsshkexinitconfig Kex, xsshauthguardpolicy AuthGuard, xstrview Version, xstrview User, "
                                "xsshclienthostproc HostKey, ptr HostKeyData, xsshclientauthproc Authenticate, "
                                "ptr AuthenticateData, size_t OutputInitial, size_t OutputLimit, bool ProbeNone",
        "xsshclientnextkind": "",
        "xsshclientnext": "xstrview Text, xbytesview Data, xsshclientnextkind Kind",
        "xsshclientcore": "xsshclientcoreconfig Config, bytes Output, char* AuthMethods, size_t OutputCapacity, "
                          "size_t AuthMethodsSize, bool AuthPartialSuccess, bool Initialized, uint32 Guard",
    }
    if (records != {k: ", ".join(v.get("fieldDeclarations", [])) for k, (v,) in client_core(table["records"]).items()}
            or set(client_core(table["callbacks"])) != {"xsshclienthostproc", "xsshclientauthproc"}):
        raise ValueError("review the XSSH client core configuration and callbacks")
    tags = {k: int(v["declaration"].split()[-1]) for k, (v,) in client_core(table["enumerators"]).items()}
    tags.update({k: json.loads(v["declaration"].split(None, 2)[2].removesuffix("u"))
                 for k, (v,) in client_core(table["macros"]).items()})
    prefix = []
    for name, value in tags.items():
        kind = "string" if isinstance(value, str) else "c_uint"
        prefix.append(f"export const {kind} {name} = {json.dumps(value)}")
    prefix.extend(["", 'export extern "XL6SshClientCoreConfig" struct ClientCoreConfig @header("xlang_xssh_session_tcp.h")',
                   "    AuthGuardPolicy AuthGuard", "    c_size OutputInitial", "    c_size OutputLimit", "    bool ProbeNone",
                   "end", ""])
    lines, mapping = [], {}
    for op, signature in [
        ("CoreConfigInit", "@c_outputs(0,1) func clientConfigInit() as (bool, ClientCoreConfig)"),
        ("CoreInit", "@c_ref(0) @c_text_view(1) @c_text_view(2) func clientInit(ClientCoreConfig config, string user, string version) as c_int"),
        ("CoreDefault", "@c_text_view(0) func clientInit(string user) as c_int"),
        ("CoreClear", "func clientClear() as bool"),
        ("CoreNext", "@c_outputs(-1,2) func clientNext(c_double timerSeconds) as (c_int, c_uint)"),
        ("CoreObserve", "func clientObserve() as c_int"),
        ("CoreHostKeyAccept", "func clientAcceptHostKey() as c_int"),
        ("CoreHostKeyReject", "func clientRejectHostKey() as c_int"),
        ("CoreAuthMethods", '@c_span(0,"void*","size_t") @c_outputs(-1,3,4) func clientMethods(Buffer output) as (c_int, c_size, bool)'),
        ("PasswordAuth", '@c_span(0,"const void*","size_t") @c_outputs(-1,4) func clientPassword(Buffer password, c_double timerSeconds) as (c_int, c_uint)'),
        ("Ed25519Auth", '@c_span(0,"const void*","size_t") @c_ref(1) @c_outputs(-1,5) func clientEd25519(Buffer input, Ed25519IdentityView key, c_double timerSeconds) as (c_int, c_uint)'),
    ]:
        name = "xrtSshClient" + ("CoreInit" if op == "CoreDefault" else op)
        symbol = "xl6SshClient" + op
        scope = "static " if op == "CoreConfigInit" else ""
        line = f'{scope}extern "{symbol}" @no_raise {signature}'
        lines.append("    " + line)
        mapping.setdefault(name, dict(owner="SessionTcp", direct=False, symbol=symbol, overloads=[]))["overloads"].append(line)
    if set(mapping) != set(client_core(table["functions"])) or len(tags) != 14:
        raise ValueError("review client core API and tags")
    return prefix, lines, mapping, tags


def check_client_core(check):
    check("xl6SshClientCoreConfigInit", "xrtSshClientCoreConfigInit(&value)", "config->AuthGuard = value.AuthGuard",
          "config->OutputInitial = value.OutputInitial", "config->OutputLimit = value.OutputLimit", "config->ProbeNone = value.ProbeNone")
    check("deferClientHost", "return XSSH_CLIENT_HOST_DEFER;")
    check("releaseClient", "xrtSshClientCoreClear(&self->client->core);", "xrtFree(self->client);", "self->client = NULL;")
    check("Clear", "releaseClient(self);", "self->bridge.route.ready = false;")
    check("xl6SshClientCoreInit", "self->value.Session.Role != XSSH_ROLE_CLIENT", "readerBusy(self)",
          "xrtSshSessionTcpAction(&self->value) != XSSH_SESSION_ACTION_WRITE_IDENTIFICATION",
          "xrtSshClientCoreConfigInit(&settings)", "settings.AuthGuard = config->AuthGuard;",
          "settings.OutputInitial = config->OutputInitial;", "settings.OutputLimit = config->OutputLimit;",
          "settings.ProbeNone = config->ProbeNone;", "!user.Size || !version.Size || version.Size > XSSH_IDENTIFICATION_MAX",
          "user.Size > SIZE_MAX - sizeof(XL6SshClientCore) - version.Size",
          "xrtCalloc(1, sizeof(*client) + version.Size + user.Size)", "memcpy(storage, version.Data, version.Size)",
          "memcpy(storage + version.Size, user.Data, user.Size)", "settings.Version = (xstrview){storage, version.Size};",
          "settings.User = (xstrview){storage + version.Size, user.Size};", "settings.HostKey = deferClientHost;",
          "xrtSshClientCoreInit(&client->core, &settings)", "xrtFree(client);",
          "!self->reading && !xl6SshSessionReaderInit(self)", "xrtSshClientCoreClear(&client->core);",
          "xrtFree(client);", "self->client = client;")
    check("xl6SshClientCoreDefault", "xl6SshClientCoreInit(self, NULL, user, XRT_STR_LITERAL(XSSH_CLIENT_VERSION_DEFAULT))")
    check("xl6SshClientCoreClear", "!self->client || readerBusy(self) || self->value.Transport.ReadPending || self->value.Transport.WritePending",
          "releaseClient(self);")
    check("xl6SshSessionReaderClear", "if (self->client) return false;", "xrtSshSessionReaderClear(&self->reader)")
    check("xl6SshSessionReaderPrepare", "self->client->observed = false", "value.Session.Kind == XSSH_SESSION_PACKET_AUTH",
          "value.Session.Message.Auth == XSSH_AUTH_SESSION_PACKET_FAILURE", "self->value.Session.Auth.Failure",
          "xl6SshMessageRange(base, failure.Methods.Data, failure.Methods.Size)", "failure.PartialSuccess", "xl6SshSessionProject(")
    check("xl6SshClientCoreObserve", "self->reader.State != XSSH_SESSION_READER_READY", "if (client->observed) return XSSH_OK;",
          "packet.Session.Kind = session->ReadPending", "packet.Session.Message.Auth = session->Auth.ReadPending",
          "self->reader.PlainSpan.Data;", "front.Size < length",
          "xl6SshMessagePayload(base, length, &client->failure.Methods, &methods)",
          "session->Auth.Failure.PartialSuccess = client->failure.PartialSuccess;",
          "xrtSshClientCoreObserve(&client->core, &self->value, &packet)", "session->Auth.Failure = (xsshauthfailure){0};",
          "client->observed = code == XSSH_OK;")
    check("xl6SshSessionReaderCommit", "self->client && !self->client->observed", "xl6SshClientCoreObserve(self)",
          "if (status != XSSH_OK) return status;", "wipeReaderPlain(self);", "xrtSshSessionReaderCommit(")
    check("xl6SshClientCoreAuthMethods", "xrtSshClientCoreAuthMethods(&self->client->core, partial)",
          "*size = methods.Size;", "methods.Size > capacity", "memcpy(output, methods.Data, methods.Size)")
    check("advanceClient", "!(timer >= 0.0 && timer <= DBL_MAX)", "!client || !self->reading || self->value.Session.Failed",
          "!client->awaiting || xrtSshSessionTcpAction(&self->value) != XSSH_SESSION_ACTION_WRITE_AUTH_REQUEST",
          "readerBusy(self) || self->value.Transport.ReadPending || self->value.Transport.WritePending",
          "*kind = XSSH_CLIENT_NEXT_TRANSACTION;", "core->Config.Authenticate = authenticate;",
          "core->Config.AuthenticateData = context;", "xrtSshClientCoreNext(core, &self->value, &self->reader, timer, &next)",
          "core->Config.Authenticate = NULL;", "core->Config.AuthenticateData = NULL;",
          "xrtSshSessionTcpIdentificationWritePrepare(&self->value, next.Text)",
          "tcpSessionWrite(self, next.Data, timer, -1, 0, NULL, &packet)", "client->awaiting = next.Kind == XSSH_CLIENT_NEXT_AUTH;",
          "if (authenticate && core->Output) xrtSecureZero(core->Output, core->OutputCapacity);")
    check("xl6SshClientCoreNext", "advanceClient(self, timer, NULL, NULL, kind)")
    for op in ("Accept", "Reject"):
        check("xl6SshClientCoreHostKey" + op, "!self->client || readerBusy(self)",
              "xrtSshClientCoreHostKey" + op + "(&self->client->core, &self->value)")
    check("xl6SshClientPasswordAuth", "xstrview password = {data, size};",
          "advanceClient(self, timer, xrtSshClientPasswordAuth, &password, kind)")
    check("xl6SshClientEd25519Auth", "xl6SshIdentityFields(input, length, view, &identity)",
          "advanceClient(self, timer, xrtSshClientEd25519Auth, &identity, kind)")
