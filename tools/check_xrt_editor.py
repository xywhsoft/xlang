"""Exercise installed XRT example calls through xlangs and compare them with the IDE catalog."""

import argparse
import json
import os
from pathlib import Path
import shutil
import sys
from unittest.mock import patch

from check_xrt_package_inputs import ROOT, digest, member, read
from eco_packages import XRT_BINDINGS, digest as tree_hash

sys.path.insert(0, str(ROOT / "ide/tools"))
from check_language_definitions import position
from check_lsp_automatic_diagnostics import AutomaticClient


# Each call has one public declaration. Keep aliases as written in the lesson.
CASES = {
    "xacme": ("registry.xl", "xacme.DnsProvider.ProviderId(", "xacme.DnsProvider.ProviderId"),
    "xcron": ("describe_local.xl", "crontab.isValid(", "xcron.isValid"),
    "xhttp": ("inspect_set_cookie.xl", "xhttp.parseSetCookie(", "xhttp.parseSetCookie"),
    "xhttp-client": ("reuse_cached_response.xl", "client.HttpClient.defaults(", "xhttp_client.HttpClient.defaults"),
    "xhttp-policy": ("choose_retry_delay.xl", "policy.RetryPolicy.statusDefault(", "xhttp_policy.RetryPolicy.statusDefault"),
    "xhttp-server": ("configure_event_reply.xl", "server.sendComment(", "xhttp_server.sendComment"),
    "ximap": ("watch_local_mailbox.xl", "imap.mailboxInfoUpdate(", "ximap.mailboxInfoUpdate"),
    "xjwt": ("require_issuer_and_audience.xl", "xjwt.sign(", "xjwt.sign"),
    "xllm": ("estimate_text.xl", "model.Llm.estimateTextTokens(", "xllm.Llm.estimateTextTokens"),
    "xllm-session": ("output_budget.xl", "session.Session.computeOutputReserve(", "xllm_session.Session.computeOutputReserve"),
    "xmail": ("inspect_multipart.xl", "mail.messageMultipartInfo(", "xmail.messageMultipartInfo"),
    "xmqtt": ("compat_subscribe.xl", "mqtt.subscribe(", "xmqtt.subscribe"),
    "xoauth2": ("reuse_transport.xl", "oauth.cleanupPending(", "xoauth2.cleanupPending"),
    "xpop3": ("capability_line.xl", "pop.Pop3.capability(", "xpop3.Pop3.capability"),
    "xredis": ("compat_arguments.xl", "redis.encode(", "xredis.encode"),
    "xrpc": ("methods_lookup.xl", "rpc.Methods.open(", "xrpc.Methods.open"),
    "xrudp": ("transport_parameters.xl", "r.Handshake.parametersEncode(", "xrudp.Handshake.parametersEncode"),
    "xsmtp": ("reply_sequence.xl", "smtp.Smtp.replyParserInit(", "xsmtp.Smtp.replyParserInit"),
    "xssh": ("methods_identity.xl", "s.AuthMethod.hostNameValid(", "xssh.AuthMethod.hostNameValid"),
    "xtp": ("tls_preferences.xl", "t.Session.tlsPolicyInit(", "xtp.Session.tlsPolicyInit"),
    "xwork": ("error_names.xl", "work.Work.errorCodeName(", "xwork.Work.errorCodeName"),
    "xws": ("configure_connection.xl", "ws.ConnectionOptions.defaults(", "xws.ConnectionOptions.defaults"),
    "xws-client": ("connect_synchronously.xl", "websocket.Client.request(", "xws_client.Client.request"),
    "xws-group": ("group_lifecycle.xl", "groups.Group.open(", "xws_group.Group.open"),
    "xws-server": ("configure_server.xl", "websocket.Server.valid(", "xws_server.Server.valid"),
}


def require(test, message):
    if not test:
        raise ValueError(message)


def location(runtime, package, row, name):
    prefix = f"release/{runtime.name}/extlibs/{package}/"
    source = row["source"]
    require(source.startswith(prefix), f"unexpected catalog path for {name}")
    target = member(runtime / "extlibs" / package, source[len(prefix):])
    number = row["sourceLine"] - 1
    lines = target.read_text("utf8").splitlines()
    require(0 <= number < len(lines), f"bad source line for {name}")
    text = lines[number]
    keyword = "get " if row.get("signature", "").startswith("get ") else "func "
    token = text.index(keyword + name + "(") + len(keyword)
    start = position(text, token)
    start["line"] = number
    end = dict(start, character=start["character"] + len(name))
    return dict(uri=target.as_uri(), range=dict(start=start, end=end))


def completion(result, word, span, declaration, alternatives=()):
    """Require exactly one edit for each allowed declaration, in any order."""
    require(result["available"], f"completion unavailable for {word}")
    matches = [item for item in result["items"] if item["label"] == word]
    expected = [declaration, *alternatives]
    require(len(matches) == len(expected), f"ambiguous or absent completion for {word}")
    for item in matches:
        edit = item["textEdit"]
        require(edit["range"] == span and edit["newText"] == word, f"incorrect replacement for {word}")
    for target in expected:
        choices = [item for item in matches if item["data"]["declaration"] == target]
        require(len(choices) == 1, f"incorrect completion target for {word}")
        if target == declaration:
            selected = choices[0]["detail"]
    return selected


def probe(client, entry, call, row, target, *, alternatives=(), typed="", buffer_output=False, payload=None,
          http_signature=None):
    body = entry.read_text("utf8")
    word = row["name"].split(".")[-1]
    getter = row["signature"].startswith("get ")
    offset = body.index(call + typed) + len(call) - (0 if getter else 1)
    start = offset - len(word)
    span = dict(start=position(body, start), end=position(body, offset))
    document = dict(uri=entry.as_uri())

    def check(version):
        result = client.call("xlang/check", dict(textDocument=document, version=version))
        require(result["ok"] and not result["diagnostics"], f"{entry.name}: {result['diagnostics'][:1]}")

    def cursor(method, pos, version=1):
        return client.call("textDocument/" + method, dict(textDocument=document, version=version, position=pos))

    client.initialize()
    client.open(entry, body)
    check(1)
    require(cursor("definition", span["start"]) == target, f"incorrect definition for {word}")
    hover = cursor("hover", span["start"])
    require(hover["range"] == span and word in hover["contents"]["value"], f"incorrect hover for {word}")
    detail = completion(cursor("completion", span["start"]), word, span, target, alternatives)
    if getter:
        signature = f"get {word}() as {row['returns']}"
        require(signature in hover["contents"]["value"] and detail == row["returns"],
                f"incorrect property type for {word}")
    else:
        help_result = cursor("signatureHelp", position(body, offset + 1 + len(typed)))
        active = help_result["signatures"][help_result["activeSignature"]]
        require(active["label"].startswith(call) and len(active["parameters"]) == len(row["parameters"]),
                f"signature mismatch for {word}")

        if row["name"] == "xwork.ModelRoute.enableDraftRecovery":
            require(help_result["activeParameter"] == 1 and
                    [p["label"] for p in active["parameters"]] == ["c_uint", "bool"],
                    "expected the tool argument correction switch")
        elif row["name"] == "xcron.Scheduler.addPrepared":
            require(help_result["activeParameter"] == 1 and
                    [p["label"] for p in active["parameters"]] == ["string", "xcron.PreparedCallback"],
                    "expected the prepared callback after the cron expression")
        elif http_signature:
            check_http_signatures(help_result, call, detail, *http_signature)
        elif payload:
            check_publish_signature(row, active, help_result["activeParameter"], detail, payload)
        elif alternatives:
            types = [p["type"] for p in row["parameters"]]
            require([p["label"] for p in active["parameters"]] == types and
                    help_result["activeParameter"] == 1 and detail == f"func({','.join(types)}) as int",
                    f"incorrect active overload for {word}")

        if buffer_output:
            check_buffer_signature(row, active, help_result["activeParameter"], detail)
        signature = active["label"]

    # Delete the end of the identifier, then apply the language server edit.
    cut = start + min(2, len(word) - 1)
    draft = body[:cut] + body[offset:]
    client.change(entry, draft, 2)
    prefix = dict(start=span["start"], end=position(draft, cut))
    result = cursor("completion", prefix["end"], 2)
    require(completion(result, word, prefix, target, alternatives) == detail, f"completion changed after edit for {word}")
    edit = next(item["textEdit"] for item in result["items"]
                if item["label"] == word and item["data"]["declaration"] == target)
    restored = draft[:start] + edit["newText"] + draft[cut:]
    require(restored == body, f"edit did not restore {word}")
    client.change(entry, restored, 3)
    check(3)
    require(cursor("definition", span["start"], 3) == target, f"stale definition for {word}")
    record = dict(example=entry.name, sourceSha256=digest(entry), catalogId=row["id"], symbol=row["name"],
                  definition=row["source"], line=row["sourceLine"], signature=signature, completion=detail)
    if row["name"] == "xacme.DnsProvider.IndexOf":
        declaration = hover["contents"]["value"]
        require(declaration.startswith("static ") and "func IndexOf(string name) as int" in declaration,
                "incorrect provider lookup declaration")
        record["external"] = declaration.startswith("static extern ")
    return record


def check_http_signatures(result, call, detail, kinds, result_type, variants):
    """Check the active slot, including the literal overloads in the snapshot lesson."""
    def qualified(kind):
        if kind == "func(HttpScopedClient) as bool":
            # Signature help resolves the exported alias in the lesson's import namespace.
            return "func(client.HttpResolverClient) as bool"
        return "xhttp." + kind if kind.startswith(("Form", "Http")) else kind

    def labels(types):
        return tuple(qualified(kind) for kind in types)

    expected = {labels(types) for types in variants}
    selected = labels(kinds)
    suffix = " as " + qualified(result_type) if result_type else ""
    require(selected in expected and detail == f"func({','.join(selected)})" + suffix,
            f"incorrect completion for {call}")
    signatures = result["signatures"]
    actual = [tuple(p["label"] for p in s["parameters"]) for s in signatures]
    require(len(actual) == len(expected) and set(actual) == expected,
            f"incomplete or duplicated signatures for {call}")
    for item, types in zip(signatures, actual):
        require(item["label"] == call + ", ".join(types) + ")" + suffix.replace(",", ", "), f"incorrect signature for {call}")
    # Before the first comma a string and a Buffer may be indistinguishable.
    # Once the comma is typed the preceding argument must select the overload.
    slot = len(kinds) - 1 if kinds else None
    active = actual[result["activeSignature"]]
    require(result.get("activeParameter") == slot and len(active) == len(selected)
            and active[:-1] == selected[:-1], f"incorrect active signature for {call}")
    # The snapshot probes put a complete literal in the ambiguous slot.
    alternatives = {types[-1] for types in expected if types and types[:-1] == selected[:-1]}
    if alternatives == {"string", "bytes"}:
        require(active == selected, f"incorrect active signature for {call}")


def http_fields(runtime, rows, out, run_probe):
    variants = {
        "FormCodec.measure": (("string",), ("string", "FormLimits"), ("Buffer",), ("Buffer", "FormLimits")),
        "FormIndex.parseInPlace": (("Buffer",), ("Buffer", "FormLimits")),
        "FormIndex.at": (("c_size",),),
        "HttpRequest.editHeaders": ((),),
        "HttpRequest.editTrailers": ((),),
        "HttpRequest.trailers": ((),),
    }
    results = {}
    for member_name, signatures in variants.items():
        owner, method = member_name.split(".")
        receiver = {"HttpRequest": "request", "FormCodec": "xhttp.FormCodec", "FormIndex": "fields"}[owner]
        result_type = {"editHeaders": "HttpRequestFieldEditor", "editTrailers": "HttpRequestFieldEditor",
                       "trailers": "HttpRequestFields?", "at": "FormRange"}.get(method, "c_size")
        symbol = "xhttp." + member_name
        found = rows.get(("xhttp", symbol), [])
        choices = {tuple(p["type"] for p in row["parameters"]): row for row in found}
        require(len(found) == len(signatures) and set(choices) == set(signatures)
                and all(row["returns"] == result_type for row in found), f"incorrect catalog for {symbol}")
        targets = {k: location(runtime, "xhttp", row, method) for k, row in choices.items()}
        source = "edit_request_fields.xl" if owner == "HttpRequest" else "form_in_place.xl"
        lesson = runtime / "extlibs/xhttp/examples" / source
        call = receiver + "." + method + "("
        for kinds in signatures:
            key = method + "(" + ",".join(kinds) + ")"
            work = out / "http-fields" / key
            work.mkdir(parents=True)
            entry = work / source
            body = lesson.read_text("utf8")
            values = {"Buffer": "input", "string": '"name=hot+tea&sample=%00%FF"',
                      "FormLimits": "limits", "c_size": "c_size(0)"}
            typed = ", ".join(values[k] for k in kinds)
            if "FormLimits" in kinds:
                body = body.replace("    auto fields =", "    xhttp.FormLimits limits\n"
                                    "    limits.MaxFields = c_size(2)\n    auto fields =", 1)
            if method in ("measure", "parseInPlace"):
                require(body.count(call + "input)") == 1, f"missing {symbol} in {source}")
                body = body.replace(call + "input)", call + typed + ")")
            entry.write_text(body, encoding="utf8", newline="\n")
            others = [target for k, target in targets.items() if k != kinds]
            results[key] = run_probe(work, entry, call, choices[kinds], targets[kinds], alternatives=others,
                                     typed=typed, http_signature=(kinds, result_type, signatures))
    return results


def reconnect(runtime, rows, out, run_probe):
    symbol = "xwork.ModelRoute.enableReconnect"
    found = rows.get(("xwork", symbol), [])
    require(len(found) == 1 and [p["type"] for p in found[0]["parameters"]] == ["string", "string"]
            and found[0]["returns"] == "bool", f"incorrect catalog for {symbol}")
    target = location(runtime, "xwork", found[0], "enableReconnect")
    work = out / "reconnect"
    work.mkdir()
    entry = work / "reconnect_model.xl"
    shutil.copyfile(runtime / "extlibs/xwork/examples" / entry.name, entry)
    case = run_probe(work, entry, "route.enableReconnect(", found[0], target)
    require(case["completion"] == "func(string,string) as bool", "unexpected model reconnect signature")
    return case


def check_buffer_signature(row, active, parameter, detail):
    # Native signatures can omit parameter names. Source signatures include them.
    symbol = row["name"]
    expected = [("index", "c_size")] if symbol == "xhttp.QueryParams.atInto" else []
    expected.append(("output", "Buffer"))
    labels = [p["label"] for p in active["parameters"]]
    require([(p["name"], p["type"]) for p in row["parameters"]] == expected
            and row["returns"] == "QueryFieldInfo", f"incorrect catalog signature for {symbol}")
    require(parameter == len(expected) - 1 and len(labels) == len(expected)
            and all(label in (kind, f"{kind} {name}") for label, (name, kind) in zip(labels, expected)),
            f"incorrect buffer parameter for {symbol}")
    types = ",".join(kind for _, kind in expected)
    require(detail == f"func({types}) as xhttp.QueryFieldInfo"
            and active["label"].endswith(" as xhttp.QueryFieldInfo"), f"incorrect result type for {symbol}")


def check_publish_signature(row, active, parameter, detail, kind):
    symbol = row["name"]
    expected = [("output", "Buffer", "")] if symbol == "xmqtt.publishFrameInto" else []
    expected += [("qos", "int", ""), ("topic", "string", ""), ("payload", kind, ""),
                 ("packetId", "int", "0"), ("retain", "bool", "false"), ("duplicate", "bool", "false")]
    result = "Buffer" if symbol == "xmqtt.publishFrame" else "c_size"
    require([(p["name"], p["type"], p["default"]) for p in row["parameters"]] == expected
            and row["returns"] == result, f"incorrect catalog signature for {symbol}")
    labels = [f"{t} {n}" + (" = ..." if default else "") for n, t, default in expected]
    require(parameter == len(expected) - 3 and [p["label"] for p in active["parameters"]] == labels,
            f"incorrect active overload or packetId position for {symbol} with {kind}")
    types = ",".join(t for _, t, _ in expected)
    require(detail == f"func({types}) as {result}" and active["label"].endswith(" as " + result),
            f"incorrect completion or result for {symbol} with {kind}")


def publish_overloads(runtime, rows, out, run_probe):
    # Ask for the next parameter only after supplying the distinguishing payload.
    payloads = {"Buffer": "sample", "string": '"abc"', "bytes": r'b"\x00\xff\x01"'}
    results = {}
    for method in ("publishFrameSize", "publishFrameInto", "publishFrame"):
        symbol = "xmqtt." + method
        found = rows.get(("xmqtt", symbol), [])
        choices = {p["type"]: row for row in found for p in row["parameters"] if p["name"] == "payload"}
        require(len(found) == 3 and choices.keys() == payloads.keys(), f"expected three overloads for {symbol}")
        targets = {k: location(runtime, "xmqtt", row, method) for k, row in choices.items()}
        source = runtime / "extlibs/xmqtt/examples/publish_buffer.xl"
        call = "mqtt." + method + "("
        for kind, value in payloads.items():
            work = out / method / kind
            work.mkdir(parents=True)
            entry = work / source.name
            body = source.read_text("utf8")
            if method == "publishFrame":
                body = body.replace("auto wire = Buffer()", 'auto wire = mqtt.publishFrame(1, "meter/7", sample, 42)')
            prefix = ("wire, " if method == "publishFrameInto" else "") + '1, "meter/7", '
            original = call + prefix + "sample, "
            require(original in body, f"missing {symbol} call in {source.name}")
            typed = prefix + value + ", "
            entry.write_text(body.replace(original, call + typed, 1), encoding="utf8", newline="\n")
            others = [target for k, target in targets.items() if k != kind]
            results.setdefault(method, {})[kind] = run_probe(
                work, entry, call, choices[kind], targets[kind], alternatives=others, typed=typed, payload=kind)
    return results


def query_buffers(runtime, rows, out, run_probe):
    source = runtime / "extlibs/xhttp/examples/query_buffer.xl"
    results = {}
    for owner, receiver, method, typed in (("QueryParams", "query", "atInto", "c_size(0), out"),
                                            ("QueryParamsIter", "fields", "nextInto", "out")):
        symbol = f"xhttp.{owner}.{method}"
        found = rows.get(("xhttp", symbol), [])
        require(len(found) == 1, f"expected one catalog item for {symbol}")
        row = found[0]
        target = location(runtime, "xhttp", row, method)
        work = out / "query-buffer" / method
        work.mkdir(parents=True)
        entry = work / source.name
        shutil.copyfile(source, entry)
        results[method] = run_probe(work, entry, f"{receiver}.{method}(", row, target,
                                    typed=typed, buffer_output=True)
    return results


def query_overloads(runtime, rows, out, run_probe):
    symbol = "xhttp.QueryParams.indexOf"
    found = rows.get(("xhttp", symbol), [])
    choices = {row["parameters"][0]["type"]: row for row in found}
    require(len(found) == 2 and set(choices) == {"string", "bytes"}, f"expected two overloads for {symbol}")
    targets = {kind: location(runtime, "xhttp", row, "indexOf") for kind, row in choices.items()}
    require(targets["bytes"] != targets["string"], "duplicate indexOf declaration")
    source = runtime / "extlibs/xhttp/examples/repeated_query_params.xl"
    result = {}
    for kind, row in choices.items():
        work = out / f"indexOf-{kind}"
        work.mkdir()
        entry = work / source.name
        prefix = 'b"tag", ' if kind == "bytes" else '"tag", '
        if kind == "bytes":
            body = source.read_text("utf8").replace('query.indexOf("tag"', 'query.indexOf(b"tag"')
            entry.write_text(body, encoding="utf8", newline="\n")
        else:
            shutil.copyfile(source, entry)
        other = "string" if kind == "bytes" else "bytes"
        result[kind] = run_probe(work, entry, "query.indexOf(", row, targets[kind],
                                 alternatives=(targets[other],), typed=prefix)
    return result


def check_member_call(symbol, call, case, parameters, result):
    """Compare method signatures as displayed under the aliases used in the lesson."""
    aliases = {"PartInfo": "mail.PartInfo", "SessionConfig": "sessions.SessionConfig",
               "HttpConnectionStatus": "http.HttpConnectionStatus", "QueryParams": "xhttp.QueryParams",
               "SchedulerCallback": "func()", "PreparedCallback": "xcron.PreparedCallback"}
    types = [aliases.get(t, t) for _, t in parameters]
    suffix = " as " + aliases.get(result, result) if result else ""
    # The original language wrapper names the argument. Static extern help uses only the type.
    arguments = types
    if symbol == "xacme.DnsProvider.IndexOf" and not case.get("external"):
        arguments = [f"{t} {name}" for name, t in parameters]
    require(case["completion"] == f"func({','.join(types)}){suffix}" and
            case["signature"] == f"{call}{', '.join(arguments)}){suffix}",
            f"incorrect signature for {symbol}")


def lesson_members(runtime, rows, out, run_probe):
    """Check the public signatures and source locations used in the lessons."""
    cases = {}
    members = [
        ("xhttp.QueryParamsSnapshot.replaceFrom", "refresh_query_snapshot", "fields", ""),
        ("xacme.DnsProvider.IndexOf", "find_provider", "xacme.DnsProvider", "int"),
        ("xhttp_server.HttpConnectionSlot.status", "observe_connection", "slot", "HttpConnectionStatus"),
        ("xllm.ModelError.diagnosticResponseStatus", "stream_receipt", "issue", "c_ushort"),
        ("xllm.ModelError.diagnosticLastProgressKind", "stream_receipt", "issue", "c_uchar"),
        ("xllm.ModelError.diagnosticLastProgressMs", "stream_receipt", "issue", "c_uint"),
        ("xwork.ModelRoute.enableDraftRecovery", "recover_draft", "route", "bool"),
        ("xmail.MultipartCursor.nextInfo", "list_part_ranges", "cursor", "PartInfo"),
        ("xllm_session.SessionConfig.reset", "reuse_config", "config", ""),
        ("xllm_session.Session.copyConfig", "reuse_config", "first", "bool"),
    ]
    for symbol, lesson, receiver, result in members:
        module, owner, name = symbol.split(".")
        package = module.replace("_", "-")
        found = rows.get((package, symbol), [])
        require(len(found) == 1, f"expected one catalog item for {symbol}")
        row = found[0]
        getter = owner == "ModelError"
        recovery = owner == "ModelRoute"
        parameters = []
        if recovery:
            parameters = [("streamRetryLimit", "c_uint"), ("correctArguments", "bool")]
        elif name == "replaceFrom":
            parameters = [("source", "QueryParams")]
        elif name == "IndexOf":
            parameters = [("name", "string")]
            require(row["signature"].startswith("static "), f"expected static lookup for {symbol}")
        elif name == "copyConfig":
            parameters = [("output", "SessionConfig")]
        require(row["signature"].startswith("get ") == getter and row["returns"] == result and
                [(p["name"], p["type"]) for p in row["parameters"]] == parameters,
                f"incorrect catalog for {symbol}")
        work = out / "members" / name
        work.mkdir(parents=True)
        entry = work / (lesson + ".xl")
        shutil.copyfile(runtime / "extlibs" / package / "examples" / entry.name, entry)
        call = f"{receiver}.{name}" + ("" if getter else "(")
        target = location(runtime, package, row, name)
        case = run_probe(work, entry, call, row, target, typed="c_uint(1), " if recovery else "")
        if not getter:
            check_member_call(symbol, call, case, parameters, result)
        cases[symbol] = case
    return cases


def prepared_callbacks(runtime, rows, out, run_probe):
    """Check the callback factory, registration argument and independent close on supporting kits."""
    example = runtime / "extlibs/xcron/examples/reuse_callback.xl"
    plans = [
        ("PreparedCallback.open", "xcron.PreparedCallback", [("callback", "SchedulerCallback")],
         "PreparedCallback", ""),
        ("Scheduler.addPrepared", "scheduler", [("expression", "string"), ("entry", "PreparedCallback")],
         "uint64", '"0 * * * * *", '),
        ("PreparedCallback.close", "action", [], "", ""),
    ]
    # Older trial archives contain neither the lesson nor the public declarations.
    if not example.exists() and not any(
            package == "xcron" and (key.startswith("xcron.PreparedCallback") or key == "xcron.Scheduler.addPrepared")
            for package, key in rows):
        return {}
    require(example.is_file(), "missing XCRON callback lesson")
    cases = {}
    for member_name, receiver, parameters, result, typed in plans:
        word = member_name.split(".")[-1]
        symbol = "xcron." + member_name
        found = rows.get(("xcron", symbol), [])
        require(len(found) == 1, f"expected one catalog item for {symbol}")
        row = found[0]
        require(row["signature"].startswith("static ") == (word == "open") and row["returns"] == result
                and [(p["name"], p["type"]) for p in row["parameters"]] == parameters,
                f"incorrect catalog for {symbol}")
        work = out / "scheduler" / word
        work.mkdir(parents=True)
        entry = work / example.name
        shutil.copyfile(example, entry)
        call = f"{receiver}.{word}("
        require(call + typed in entry.read_text("utf8"), f"missing example call for {symbol}")
        case = run_probe(work, entry, call, row, location(runtime, "xcron", row, word), typed=typed)
        check_member_call(symbol, call, case, parameters, result)
        cases[symbol] = case
    return cases


def network_lessons(runtime, rows, out, run_probe):
    """Exercise queries, scoped callbacks and negotiated protocols using the installed examples."""
    callback = "func(HttpScopedClient) as bool"
    scoped = "xhttp_client.HttpClient.scoped"
    snapshot = "xhttp.QueryParamsSnapshot.matchesAt"
    # Text already present after the opening parenthesis determines where to request help.
    plans = [
        (scoped, "scoped_request", "client.HttpClient", "", {
            ("NetEngine", callback): "engine, ",
            ("NetEngine", "TlsClientContext", callback): "engine, trust, ",
        }),
        (snapshot, "read_query_snapshot", "fields", "bool", {
            ("int", "string"): '2, "flag"',
            ("int", "string", "string"): '2, "flag", ',
            ("int", "bytes"): '2, b"flag"',
            ("int", "bytes", "bytes"): '1, b"data", ',
        }),
        ("xhttp.QueryParams.tryParseAppend", "append_query_safely", "params", "(c_int,c_size)", {("string",): ""}),
        ("xws_client.Handshake.matchesProtocol", "check_subprotocol", "reply", "bool", {("string",): ""}),
        ("xws_server.HandshakeView.matchesProtocol", "check_subprotocol", "handshake", "bool", {("string",): ""}),
        ("xws_server.UpgradeConnectionView.matchesProtocol", "check_subprotocol", "connection", "bool",
         {("string",): ""}),
    ]
    results = {}
    for symbol, lesson, receiver, returns, variants in plans:
        module, owner, word = symbol.split(".")
        package = module.replace("_", "-")
        found = rows.get((package, symbol), [])
        choices = {tuple(p["type"] for p in row["parameters"]): row for row in found}
        require(len(found) == len(variants) and choices.keys() == variants.keys()
                and all(row["returns"] == returns for row in found), f"incorrect catalog for {symbol}")
        targets = {types: location(runtime, package, row, word) for types, row in choices.items()}
        example = runtime / "extlibs" / package / "examples" / (lesson + ".xl")
        for index, (types, typed) in enumerate(variants.items()):
            key = f"{symbol}-{index}"
            work = out / "network" / key
            work.mkdir(parents=True)
            entry = work / example.name
            body = example.read_text("utf8")
            # Exercise otherwise unrepresented overloads in a private copy of the lesson.
            if symbol == scoped and len(types) == 3:
                body += (
                    "\nfunc tryTls(NetEngine engine, TlsClientContext trust)\n"
                    "    client.HttpClient.scoped(engine, trust, func(client.HttpScopedClient http) as bool\n"
                    "        return true\n    end)\nend\n")
            elif symbol == snapshot and types == ("int", "bytes"):
                body = body.replace('fields.matchesAt(2, "flag")', 'fields.matchesAt(2, b"flag")', 1)
            elif owner == "UpgradeConnectionView":
                body += (
                    "\nfunc checkUpgrade(websocket.UpgradeConnectionView connection) as bool\n"
                    '    return connection.matchesProtocol("chat.v1")\nend\n')
            entry.write_text(body, encoding="utf8")
            call = f"{receiver}.{word}("
            require(call + typed in body, f"missing call in {example.name}: {call}{typed}")
            alternatives = tuple(target for kinds, target in targets.items() if kinds != types)
            results[key] = run_probe(work, entry, call, choices[types], targets[types], typed=typed,
                                     alternatives=alternatives, http_signature=(types, returns, variants))
    return results


def verify(server, runtime, catalog, out):
    compiler = runtime / ("xl.exe" if os.name == "nt" else "xl")
    packages = runtime / "extlibs"
    require(set(CASES) == set(XRT_BINDINGS), "the XRT example list is incomplete")
    require(not any(out.is_relative_to(p) for p in (runtime, ROOT / "release", server.parent)),
            "keep test output outside the runtime")
    out.mkdir(parents=True)

    def inputs():
        return dict(server=digest(server), compiler=digest(compiler), packages=tree_hash(packages), catalog=digest(catalog))

    original = inputs()
    index = read(catalog)
    rows = {}
    for item in index["entries"]:
        if item["category"] == "extension":
            rows.setdefault((item["module"], item["name"]), []).append(item)

    def run_probe(work, entry, call, row, target, **options):
        with patch.dict(os.environ, XLANG_PACKAGE_PATH=str(packages)):
            os.environ.pop("XLANG_SDK_ROOT", None)
            client = AutomaticClient(server, compiler, work)
        try:
            case = probe(client, entry, call, row, target, **options)
        finally:
            error = client.stop()
            (work / "transcript.json").write_text(json.dumps(client.transcript, ensure_ascii=False), encoding="utf8")
        require(client.process.returncode == 0 and not error, f"{entry}: language server exit {error[:240]}")
        case["transcriptSha256"] = digest(work / "transcript.json")
        return case

    cases = {}
    for package, (filename, call, symbol) in CASES.items():
        found = rows.get((package, symbol), [])
        require(len(found) == 1, f"expected one catalog item for {symbol}")
        row = found[0]
        target = location(runtime, package, row, symbol.split(".")[-1])
        work = out / package
        lessons = work / "示例"
        shutil.copytree(packages / package / "examples", lessons)
        cases[package] = run_probe(work, lessons / filename, call, row, target)
        print(package, symbol, "passed", flush=True)
    # At the opening parenthesis both overloads are valid. Move past the
    # first argument before asking the server to select the active signature.
    overloads = query_overloads(runtime, rows, out, run_probe)
    buffers = query_buffers(runtime, rows, out, run_probe)
    publish = publish_overloads(runtime, rows, out, run_probe)
    fields = http_fields(runtime, rows, out, run_probe)
    model = reconnect(runtime, rows, out, run_probe)
    members = lesson_members(runtime, rows, out, run_probe)
    network = network_lessons(runtime, rows, out, run_probe)
    scheduler = prepared_callbacks(runtime, rows, out, run_probe)
    require(inputs() == original, "server, runtime or catalog changed during validation")
    result = dict(inputsSha256=original, cases=cases, queryOverloads=overloads, queryBuffers=buffers,
                  publishOverloads=publish, httpFields=fields, modelReconnect=model,
                  lessonMembers=members, networkLessons=network, preparedCallbacks=scheduler,
                  scope="One call per package plus 15 XHTTP, nine MQTT, two XWORK, three XLLM, two XLLM-Session, "
                        "one XMAIL, one XACME and one XHTTP-Server probe, plus ten network lesson calls via stdio. "
                        f"Prepared XCRON calls checked: {len(scheduler)}. No GUI validation.")
    (out / "report.json").write_text(json.dumps(result, ensure_ascii=False, indent=2) + "\n", encoding="utf8")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ("server", "runtime", "catalog", "out"):
        parser.add_argument("--" + key, required=True, type=Path)
    args = parser.parse_args()
    verify(args.server.resolve(), args.runtime.resolve(), args.catalog.resolve(), args.out.resolve())
