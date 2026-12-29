"""Trace XHTTP and WebSocket public xlang entry points to the pinned native declarations."""

import argparse
from collections import defaultdict, deque
import hashlib
import json
from pathlib import Path
import re
import subprocess

from inventory_xrt_extlibs import BASELINE, inventory


PACKAGE = BASELINE.parents[3] / "lib/bindings/xhttp"
NAME = re.compile(r"\b[A-Za-z_]\w*\b")
QUOTED = re.compile(r"""(?s)"(?:\\.|[^"\\])*"|'(?:\\.|[^'\\])*'""")
DEFINITION = re.compile(r"\b(\w+)\s*(?:\([^()]*\)|=)\s*$")
CLASS = re.compile(r'^(export )?(?:extern "(?:const )?\w+\*?" )?class (\w+)')
XL = re.compile(r'\b(?:func|get|set) (\w+)\(')
EXTERN = re.compile(r'\bextern "(\w+)"')


def preprocess(package, artifact, sdk, *, implementation="native/xhttp.c", peers=()):
    """Expand function-generating macros, retaining only package adapter code."""
    files = sorted((package / "include").glob("*.h"))
    files += [package / item for item in artifact["cSources"] if item != implementation]
    driver = "".join(f'#include "{path.resolve().as_posix()}"\n' for path in files)
    modules = dict.fromkeys(artifact["xrtModules"])
    includes = []
    for peer in peers:
        dependency = json.loads((peer / "xlang.package.json").read_bytes())
        modules.update(dict.fromkeys(dependency["artifact"]["xrtModules"]))
        includes.extend(["-I", peer / "include"])
    command = ["gcc", "-std=gnu11", "-E", "-x", "c",
               *("-D" + name for name in modules), *includes,
               "-I", sdk, "-I", package / "include", "-I", package / "native",
               "-include", sdk / "__xl_runtime/xrt_decl.h",
               "-include", sdk / "__xl_runtime/xruntime_decl.h", "-"]
    result = subprocess.run(command, input=driver.encode(), capture_output=True, timeout=90)
    if result.returncode:
        raise ValueError(result.stderr.decode("utf8", "replace")[-2000:])
    keep = False
    lines = []
    allowed = {}
    files = {path.resolve() for path in files}
    for line in result.stdout.decode("utf8", "replace").splitlines():
        marker = re.match(r'^# \d+ "([^"]+)"', line)
        if marker:
            path = marker[1].replace("\\\\", "/")
            if path not in allowed:
                allowed[path] = not path.startswith("<") and Path(path).resolve() in files
            keep = allowed[path]
        elif keep and line:
            lines.append(line)
    return "\n".join(lines)


def native_graph(code):
    """Collect references in function bodies and callback tables, excluding prototypes."""
    graph = defaultdict(set)
    code = QUOTED.sub(" ", code)
    level = start = 0
    for token in re.finditer("[{};]", code):
        if token[0] == "{":
            if not level:
                head = code[start:token.start()].strip()
                body = token.end()
            level += 1
        elif token[0] == "}":
            level -= 1
            if level < 0:
                raise ValueError("unexpected closing brace in XHTTP adapters")
            if not level:
                match = DEFINITION.search(head)
                if match:
                    graph[match[1]].update(NAME.findall(code[body:token.start()]))
                start = token.end()
        elif not level:
            start = token.end()
    if level:
        raise ValueError("incomplete XHTTP adapters")
    return graph


def entries(sources):
    """Track public bindings and explicit calls into private wrappers and drops."""
    methods = defaultdict(set)
    public = set()
    for text in sources.values():
        owner = body = None
        exported = False
        for raw in text.splitlines():
            line = raw.rstrip()
            if not line:
                continue
            if line.lstrip().startswith("//"):
                continue
            cls = CLASS.match(line)
            if cls:
                owner, exported = cls[2], bool(cls[1])
                fields = {}
                policy = re.search(r'@policy\("(\w+)"\)', line) if '@lifetime("owned")' in line else None
                continue
            if line == "end":
                owner = body = None
                continue
            if body:
                if line == "    end" and owner:
                    body = None
                else:
                    code = QUOTED.sub(" ", line).split("//", 1)[0]
                    methods[body].update(re.findall(r"\b(\w+(?:\.\w+)?)\s*\(", code))
                    # Generic route tables call the native index through a typed
                    # private field. Resolve only explicit self.field.method() calls.
                    if owner:
                        for field, member in re.findall(r"\bself\.(\w+)\.(\w+)\s*\(", code):
                            if field in fields:
                                methods[body].add(f"{fields[field]}.{member}")
                        for member in re.findall(r"\bself\.(\w+)\s*\(", code):
                            methods[body].add(f"{owner}.{member}")
                    # cstring.take adopts the allocation and calls the named drop later.
                    methods[body].update(re.findall(r"\bcstring\.take\(\w+,\s*(\w+)\)", code))
                continue
            if owner:
                field = re.fullmatch(r"    private (\w+) (\w+)", line)
                if field:
                    fields[field[2]] = field[1]
                    continue
            if owner and line.startswith("    create("):
                line = line.replace("create(", "func create(", 1)
            decl = XL.search(line)
            if not decl:
                continue
            name = f"{owner}.{decl[1]}" if owner else decl[1]
            visible = (exported and not line.lstrip().startswith("private ")
                       if owner else line.startswith("export "))
            if visible:
                public.add(name)
            foreign = EXTERN.search(line)
            if foreign:
                methods[name].add(foreign[1])
                # An explicit close dispatches through the registered
                # descriptor, even if cpp expands away its rollback alias.
                if owner and policy and foreign[1] == "xl6ForeignViewCloseV1" and "@c_control(0)" in line:
                    methods[name].add(policy[1])
                factory = re.search(r"@factory\(\d+,\d+,(\w+)\)", line)
                if factory:
                    methods[name].add(factory[1])
            else:
                body = name
    return public, methods


CLIENT_ENTRIES = {
    "xrtHttpClientCreateWithResolver": "HttpClient.withResolver",
    "xrtHttpClientEngine": "HttpClient.withEngine",
    "xrtHttpCallWorker": "HttpCall.withWorker",
    "xrtHttpResultResponse": "HttpResult.withResponse",
    "xrtHttpResultTcp": "HttpResult.withTcp",
    "xrtHttpResultTls": "HttpResult.withTls",
    "xrtHttp1CallTcp": "HttpUpgradeSlot.startTcp",
    "xrtHttp1CallTls": "HttpUpgradeSlot.startTls",
}


WS_CLIENT_ENTRIES = {
    "xrtWsClientRequestCreate": "Client.prepare",
    "xrtWsClientRequestClone": "Client.prepare",
    "xrtWsClientCheck": "Client.check",
    "xrtWsConnect": "Client.connect",
    "xrtWsConnectRequest": "Client.connect",
    "xrtWsConnectSync": "Client.connectSync",
    "xrtWsConnectRequestSync": "Client.connectSync",
    "xrtWsConnectAsync": "Client.connectAsync",
    "xrtWsConnectRequestAsync": "Client.connectAsync",
    "xrtWsClientResultRef": "ConnectFuture.result",
    "xrtWsClientResultConnection": "ConnectResult.info",
    "xrtWsClientResultResponse": "ConnectResult.info",
    "xrtWsClientResultTakeConnection": "ConnectResult.takeConnection",
    "xrtWsClientResultTakeResponse": "ConnectResult.takeResponse",
}


WS_ENTRIES = {
    "xrtWsConnRef": "Connection.retain",
    "xrtWsConnDestroy": "Connection.close",
    "xrtWsConnTcp": "ConnectionView.hasTcp",
    "xrtWsConnTls": "ConnectionView.hasTls",
    "xrtWsConnTcpRef": "Connection.withTcp",
    "xrtWsConnTlsRef": "Connection.withTls",
    "xrtWsConnWorker": "Connection.withWorker",
    "xrtWsConnSendRef": "ConnectionView.sendRef",
    "xrtWsConnTextRef": "ConnectionView.textRef",
    "xrtWsConnBinaryRef": "ConnectionView.binaryRef",
    "xrtWsWriterWriteRef": "WriterView.writeRef",
    "xrtWsWriterFinishRef": "WriterView.finishRef",
    "xrtWsConnSendRefAsync": "Connection.sendRefAsync",
    "xrtWsConnTextRefAsync": "Connection.textRefAsync",
    "xrtWsConnBinaryRefAsync": "Connection.binaryRefAsync",
}


GROUP_ENTRIES = {
    "xrtWsGroupDestroy": "Group.close",
    "xrtWsGroupOpDestroy": "GroupOperation.close",
    "xrtWsGroupSnapshotDestroy": "GroupSnapshot.close",
    "xrtWsGroupTextRefAsync": "Group.textRefAsync",
    "xrtWsGroupBinaryRefAsync": "Group.binaryRefAsync",
    "xrtWsGroupSendRefAsync": "Group.sendRefAsync",
}


def shortest_paths(graph, public, expected):
    queue = deque()
    for label in sorted(public):
        queue.append([label])
    mapping = {}
    visited = set()
    symbols = graph.keys() | expected
    while queue:
        path = queue.popleft()
        name = path[-1]
        if name in visited:
            continue
        visited.add(name)
        if name in expected:
            mapping[name] = path
        elif name in graph:
            queue.extend(path + [item] for item in sorted(graph[name] & symbols))
    return mapping


def trace(sources, code, expected, required=None, adapters=None):
    """Follow each native function from a public entry, checking specific overload families when requested."""
    graph = native_graph(code)
    public, methods = entries(sources)
    graph.update(methods)
    mapping = shortest_paths(graph, public, expected)
    # Shared C dispatchers cannot by themselves prove that both public
    # constructors exist, or that a transport has more than a presence test.
    for symbol, entry in (required or {}).items():
        if entry not in public or symbol not in expected:
            raise ValueError(f"missing public route for {symbol} through {entry}")
        # Overloads have a single xlang name. If a dispatcher routes by
        # argument shape, insist on the matching C adapter for each path.
        adapter = (adapters or {}).get(symbol)
        if adapter:
            if adapter not in methods[entry]:
                raise ValueError(f"missing adapter {adapter} for {entry}")
            tail = shortest_paths(graph, {adapter}, expected).get(symbol)
            route = [entry, *tail] if tail else None
        else:
            route = shortest_paths(graph, {entry}, expected).get(symbol)
        if not route:
            raise ValueError(f"unreachable {symbol} through {entry}")
        mapping[symbol] = route
    missing = sorted(expected - mapping.keys())
    if missing:
        raise ValueError(f"unreachable XHTTP declarations ({len(missing)}): {missing}")
    return dict(sorted(mapping.items()))


# A reviewed C API may also list accessors, retention operations or
# configuration helpers. Trace each of those separately to its own native
# function or binding adapter. They cannot prove a path to the original API.
SERVER_RELATED = {
    "xrtHttpStaticPathMap": {"HttpStaticPath.path": "xl6StaticPathValue"},
    "xrtHttpServerMuxMatch": {"HttpMatchedRouter.retain": "xrtHttpServerRouterRef"},
    "xrtHttpStaticResponseBuild": {"HttpStaticResponse.fieldAt": "xl6StaticResponseField"},
    "xrtHttpRouteMatch": {"HttpRouteParams.nameAt": "xl6HttpRouteNameAt",
                          "HttpRouteParams.valueAt": "xl6HttpRouteValueAt"},
    "xrtHttpRouteParam": {"HttpRouteParam.name": "xl6HttpParamName",
                          "HttpRouteParam.value": "xl6HttpParamValue",
                          "HttpRouteParam.size": "xl6HttpParamSize",
                          "HttpRouteParam.equals": "xl6HttpParamEquals"},
    "xrtHttpRouterMethods": {"HttpRouteMethods.at": "xl6HttpMethodAt",
                             "HttpRouteMethods.matches": "xl6HttpMethodMatches"},
    "xrtHttpConnServer": {"HttpServerControl.retain": "xrtHttpServerRef"},
    "xrtHttpConnRequest": {"HttpRequestView.retain": "xrtHttpServerRequestRef",
                           "HttpRequestView.retainInto": "xrtHttpServerRequestRef"},
    "xrtHttpServerConfigInit": {"HttpListenerList.open": "xl6HttpListenerListOpen",
                                "HttpListenerList.add": "xl6HttpListenerListAdd",
                                "HttpListenerList.count": "xl6HttpListenerListCount",
                                "HttpListenerList.close": "xl6HttpListenerListPolicy"},
}


def server_paths(sources, code, reviewed, *, related=None):
    """Trace reviewed entry points, keeping calls and owned equivalents separate."""
    graph = native_graph(code)
    native = set(graph)
    public, methods = entries(sources)
    graph.update(methods)
    expected = set(reviewed)
    direct, equivalent, paths = {}, {}, {}
    for symbol, item in sorted(reviewed.items()):
        if item["status"] == "unmapped":
            raise ValueError(f"missing HTTP server review for {symbol}")
        target = symbol
        if item["status"] == "equivalent":
            target = "xrtHttpServerUseOwned" if symbol == "xrtHttpServerUse" else "xrtHttpServerRouteEvents"
        helpers = SERVER_RELATED.get(symbol, {})
        calls = set(item["members"]) - helpers.keys()
        if not calls:
            raise ValueError(f"no direct entry point for {symbol}")
        routes = []
        for entry in sorted(item["members"]):
            if entry not in public:
                raise ValueError(f"missing public route for {symbol} through {entry}")
            if entry in helpers:
                other = helpers[entry]
                if other.startswith("xl6") and other not in native:
                    raise ValueError(f"missing binding adapter for {entry}: {other}")
                route = shortest_paths(graph, {entry}, expected | {other}).get(other)
                if not route:
                    raise ValueError(f"unreachable helper for {symbol} through {entry} to {other}")
                if related is not None:
                    related.setdefault(symbol, {})[entry] = route
                continue
            if entry not in paths:
                paths[entry] = shortest_paths(graph, {entry}, expected)
            route = paths[entry].get(target)
            if not route:
                raise ValueError(f"unreachable {symbol} through {entry} to {target}")
            routes.append(route)
        (direct if symbol == target else equivalent)[symbol] = routes
    return direct, equivalent


def audit(package, sdk, baseline=BASELINE):
    package = package.resolve()
    manifest = json.loads((package / "xlang.package.json").read_bytes())
    artifact = manifest["artifact"]
    lock = json.loads(baseline.read_bytes())
    name = manifest["name"]
    if name == "xhttp":
        count, peers = 719, ()
    elif name == "xhttp-policy":
        count, peers = 135, (package.parent / "xhttp",)
    elif name == "xhttp-server":
        count, peers = 141, (package.parent / "xhttp",)
    elif name == "xhttp-client":
        count, peers = 87, (package.parent / "xhttp", package.parent / "xhttp-policy")
    elif name == "xws":
        count, peers = 68, ()
    elif name == "xws-group":
        count, peers = 38, (package.parent / "xws",)
    elif name == "xws-server":
        count = 14
        peers = tuple(package.parent / dep for dep in ("xhttp", "xhttp-server", "xws"))
    elif name == "xws-client":
        count = 17
        peers = tuple(package.parent / dep for dep in ("xhttp", "xhttp-policy", "xhttp-client", "xws"))
    else:
        raise ValueError(f"unsupported HTTP package {name}")
    module = name.replace("-", "_")
    spec = lock["products"][name]
    header = (package / f"vendor/{name}.h").read_bytes()
    if hashlib.sha256(header).hexdigest() != spec["implementationHeader"]["sha256"]:
        raise ValueError(f"mismatched {name} upstream header")
    macro = module.upper() + "_IMPLEMENTATION"
    public, marker, implementation = header.decode().partition(f"#if defined({macro}) && !defined({macro}_ONCE)")
    expected = set(inventory(public)["functions"])
    if not marker or len(expected) != count:
        raise ValueError(f"unexpected {name} declaration boundary or count")
    sources = {path: (package / path).read_text("utf8") for path in artifact["xlSources"]}
    code = preprocess(package, artifact, sdk.resolve(), implementation=f"native/{module}.c", peers=peers)
    required = {"xhttp-client": CLIENT_ENTRIES, "xws-client": WS_CLIENT_ENTRIES,
                "xws-group": GROUP_ENTRIES,
                "xws-server": {"xrtWsServerReply": "RequestHandshakeView.reply"}}
    adapters = {"xrtWsConnect": "xl6XwsClientConnect",
                "xrtWsConnectRequest": "xl6XwsClientConnectRequest"} if name == "xws-client" else None
    if name == "xhttp-server":
        from check_xhttp_server_surface import ADAPTERS, language_functions
        adapters = {path: (package / path).read_text(encoding="utf8") for path in ADAPTERS}
        reviewed = language_functions(dict.fromkeys(expected), adapters, implementation)
        related = {}
        paths, equivalent = server_paths(sources, code, reviewed, related=related)
        return dict(revision=lock["revision"], mapping={key: rows[0] for key, rows in paths.items()},
                    functions=len(paths), equivalent=equivalent, related=related, declarations=len(expected), paths=paths,
                    status={key: reviewed[key]["status"] for key in sorted(reviewed)},
                    scope="Static paths for reviewed members, with separate paths for related operations "
                          "and owned replacements. This does not prove runtime behavior.")
    if name == "xws":
        # Only the client can consume an HTTP Upgrade slot. Audit those
        # two routes independently so its other uses of xws cannot hide
        # a missing binding in the base package.
        attach = {"xrtWsConnAttach": "Client.attachTcp", "xrtWsConnAttachTls": "Client.attachTls"}
        if not attach.keys() <= expected:
            raise ValueError("missing XWS transport declarations")
        mapping = trace(sources, code, expected - attach.keys(), WS_ENTRIES)
        client = package.parent / "xws-client"
        api = json.loads((client / "xlang.package.json").read_bytes())["artifact"]
        language = {path: (client / path).read_text("utf8") for path in api["xlSources"]}
        imports = tuple(package.parent / dep for dep in ("xhttp", "xhttp-policy", "xhttp-client", "xws"))
        glue = preprocess(client, api, sdk.resolve(), implementation="native/xws_client.c", peers=imports)
        for symbol, route in trace(language, glue, set(attach), attach).items():
            mapping[symbol] = ["xws-client", *route]
        mapping = dict(sorted(mapping.items()))
    else:
        mapping = trace(sources, code, expected, required.get(name), adapters)
    return dict(revision=lock["revision"], mapping=mapping, functions=len(mapping),
                scope="Static source reachability including function references, callbacks and cleanup. "
                      "This does not establish behavior or runtime coverage.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sdk", type=Path, required=True)
    parser.add_argument("--package", type=Path, default=PACKAGE)
    parser.add_argument("--out", type=Path)
    args = parser.parse_args()
    try:
        report = audit(args.package, args.sdk)
        if args.out:
            args.out.write_text(json.dumps(report, indent=2) + "\n", encoding="utf8")
    except (ValueError, OSError, KeyError, subprocess.TimeoutExpired) as error:
        parser.exit(1, f"XHTTP API audit failed: {error}\n")
    extra = f", {len(report['equivalent'])} equivalent shortcuts" if "equivalent" in report else ""
    print(f"{args.package.name}: traced {report['functions']} native declarations{extra}")


if __name__ == "__main__":
    main()
