"""Trace installed XMQTT native bindings back to their pinned public declarations."""

import argparse
from collections import defaultdict
import hashlib
import json
from pathlib import Path
import re
import subprocess

from check_xhttp_surface import entries, native_graph, preprocess, shortest_paths
from inventory_xrt_extlibs import BASELINE, inventory


RESET = "xmqttServerCompleteSessionReset"
COMMIT = "xmqttServerCompleteSessionCommit"
SPECIAL = {
    "ClientConfigInit": "Client.defaults",
    "ClientDialConfigInit": "Client.dialDefaults",
    "ClientTlsConfigInit": "Client.tlsDefaults",
    "ClientWsConfigInit": "Client.wsDefaults",
    "ClientWsConnectConfigInit": "Client.wsConnectDefaults",
    "ClientClose": "Client.abort",
    "ClientDestroy": "Client.close",
    "ClientTlsTakeResume": "Client.takeTlsResume",
    "ClientStoreOutcome": "ClientWrite.storeOutcome",
    "ClientWsAttachTcp": "WsHandoff.attachTcp",
    "ClientWsAttachTls": "WsHandoff.attachTls",
    "ServerConfigInit": "Server.defaults",
    "ServerAuthConfigInit": "Server.authDefaults",
    "ServerCreate": "Server.start",
    "ServerCreateAuth": "Server.startAuth",
    "ServerCreateAuthRequired": "Server.startAuthRequired",
    "ServerAttach": "Server.listenTcp",
    "ServerAttachTls": "Server.listenTls",
    "ServerAttachWs": "Server.listenWs",
    "ServerAttachWss": "Server.listenWss",
    "ServerRestoreRetained": "Server.restoreRetainedColumns",
    "ServerRestoreSessions": "Server.restoreSessionColumns",
    "ServerVisitTransactionRecipients": "ServerSessionRequest.visitRecipients",
    "ServerVisitTransactionSubscriptions": "ServerSessionRequest.visitSubscriptions",
    "ServerCompleteSessionCommit": "ServerSessionRequest.complete",
    "ServerCompleteRetained": "ServerRetainedRequest.complete",
    "ServerClose": "Server.stop",
    "ServerDestroy": "Server.close",
}


def entry_for(name):
    suffix = name.removeprefix("xmqtt")
    if suffix in SPECIAL:
        return SPECIAL[suffix]
    for owner in ("Client", "Server"):
        if suffix.startswith(owner):
            method = suffix[len(owner):]
            return f"{owner}.{method[:1].lower()}{method[1:]}"
    return None


def add_unit(graph, path, code):
    """Keep local names such as destroy and complete scoped to their translation unit."""
    unit = native_graph(code)
    private = {name: f"{path}:{name}" for name in unit if not name.startswith(("xl6", "xmqtt"))}
    for name, calls in unit.items():
        graph[private.get(name, name)].update(private.get(call, call) for call in calls)


def trace(sources, graph, expected, header):
    # Session reset tickets are a public alias. Only count this path if the
    # pinned implementation still forwards both arguments without alteration.
    if RESET not in expected or COMMIT not in expected or not re.search(
        r"\bxmqttServerCompleteSessionReset\s*\(\s*xmqttserversessionresetticket\s*\*\s*Ticket\s*,"
        r"\s*xmqttserversessionresetresult\s+Result\s*\)\s*{\s*return\s+"
        r"xmqttServerCompleteSessionCommit\s*\(\s*Ticket\s*,\s*Result\s*\)\s*;\s*}", header
    ):
        raise ValueError("session reset is not the audited commit alias")
    public, methods = entries(sources)
    combined = {**graph, **methods}
    direct = expected - {RESET}
    mapping = shortest_paths(combined, public, direct)
    for name in sorted(direct):
        entry = entry_for(name)
        if not entry:
            continue
        route = shortest_paths(combined, {entry}, direct).get(name)
        if entry not in public or not route:
            raise ValueError(f"missing {entry} route to {name}")
        mapping[name] = route
    if missing := direct - mapping.keys():
        raise ValueError(f"unreachable MQTT declarations: {sorted(missing)}")
    return dict(sorted(mapping.items()))


def handoff_source(folder, artifact):
    groups = [group for group in artifact.get("cSourceGroups", [])
              if Path(group["source"]).name == "ws_handoff.c"]
    provided = {"xl6XmqttAttachWsTcp", "xl6XmqttAttachWsTls"}
    required = {"xl6ForeignTcpHandoffV1", "xl6ForeignTlsHandoffV1"}
    if (len(groups) != 1 or set(groups[0]["providedSymbols"]) != provided
            or set(groups[0]["requiredSymbols"]) != required):
        raise ValueError("incomplete on-demand MQTT handoff group")
    return (folder / groups[0]["source"]).read_bytes()


def audit(package, sdk, baseline=BASELINE):
    lock = json.loads(baseline.read_bytes())
    manifest = json.loads((package / "xlang.package.json").read_bytes())
    if manifest["name"] != "xmqtt" or manifest.get("native", {}).get("linkage") != "dynamic":
        raise ValueError("expected an installed xmqtt native package")
    header = (package / "vendor/xmqtt.h").read_bytes()
    digest = hashlib.sha256(header).hexdigest()
    if digest != lock["products"]["xmqtt"]["implementationHeader"]["sha256"]:
        raise ValueError("mismatched xmqtt upstream header")
    prefix, marker, body = header.decode().partition("#if defined(XMQTT_IMPLEMENTATION) && !defined(XMQTT_IMPLEMENTATION_ONCE)")
    expected = set(inventory(prefix)["functions"])
    if not marker or len(expected) != 228:
        raise ValueError("unexpected xmqtt declaration boundary or count")
    artifact = manifest["artifact"]
    static = package / manifest["native"]["variants"]["static"]
    variant = json.loads(static.read_bytes())["artifact"]
    if (variant["xlSources"] != artifact["xlSources"] or
            handoff_source(package, artifact) != handoff_source(static.parent, variant)):
        raise ValueError("MQTT handoff bindings differ between provider variants")
    sources = {path: (package / path).read_text("utf8") for path in artifact["xlSources"]}
    graph = defaultdict(set)
    groups = artifact.get("cSourceGroups", [])
    for path in [*artifact["cSources"], *(group["source"] for group in groups)]:
        code = preprocess(package, dict(artifact, cSources=[path]), sdk, implementation=None)
        add_unit(graph, path, code)
    mapping = trace(sources, graph, expected, body)
    return dict(revision=lock["revision"], implementationSha256=digest, declarations=len(expected),
                reachable=len(mapping), equivalent={RESET: COMMIT}, mapping=mapping)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--package", type=Path, required=True)
    parser.add_argument("--sdk", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    try:
        result = audit(args.package.resolve(), args.sdk.resolve())
        args.out.parent.mkdir(parents=True, exist_ok=True)
        with args.out.open("x", encoding="utf8", newline="\n") as out:
            out.write(json.dumps(result, indent=2) + "\n")
    except (OSError, ValueError, KeyError, subprocess.TimeoutExpired) as error:
        parser.exit(1, f"MQTT surface check failed: {error}\n")
    print(f"{result['reachable']} reachable and {len(result['equivalent'])} equivalent MQTT declarations")


if __name__ == "__main__":
    main()
