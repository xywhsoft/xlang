"""Check the xhttp-server declaration inventory against a staged server and its language API.

The C probe compares the authoritative declaration header with the actual
implementation header selected by the package. The language table is reviewed
separately. A symbol used only inside an adapter is not a public method.
"""

import argparse
from collections import Counter
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess

from inventory_xrt_extlibs import BASELINE, DEFAULT_OUT, inventory, render
from snapshot_xrt_extlibs import read_blobs
from xrt_declaration_probe import declaration_probe, field_name


PRODUCT = "xhttp-server"
BINDINGS = BASELINE.parents[3] / "lib/bindings"
ADAPTERS = ("src/upgrade.xl", "native/upgrade.c", "include/xlang_http_tunnel.h",
            "src/mount.xl", "native/mount.c", "include/xlang_http_mount.h",
            "src/files.xl", "include/xlang_http_files.h", "native/files.c",
            "src/compress.xl", "include/xlang_http_compress.h",
            "src/mux.xl", "native/mux.c", "include/xlang_http_mux.h",
            "src/server.xl", "src/static.xl", "native/server.c",
            "src/wire.xl", "native/wire.c", "include/xlang_http_wire.h", "native/deferred.c",
            "include/xlang_http_service.h", "include/xlang_http_static.h")
# Abbreviate only the common xrtHttp prefix. An entry without a restriction
# describes the ordinary mapping, not proof of testing or delivery.
MAPPED = {
    "BodyFileFuture": "HttpFileBodyFuture.open",
    "BodyFileRangeFuture": "HttpFileBodyFuture.rangeOf",
    "ReplyFileFuture": "HttpFileReplyFuture.open",
    "ReplyFileRangeFuture": "HttpFileReplyFuture.rangeOf",
    "ConnFile": "HttpConnection.sendFile",
    "ConnFileRange": "HttpConnection.sendFileRange",
    "BodyFileConfigInit": "HttpFileSource.defaults",
    "ConnStatic": "HttpStaticSite.serve",
    "StaticFileOpen": "HttpStaticFile.open",
    "StaticFileFuture": "HttpStaticSite.openFile HttpStaticMount.openFile",
    "ReplyStaticFuture": "HttpStaticSite.reply HttpStaticMount.reply",
    "StaticFileRef": "HttpStaticFile.retain",
    "StaticFileDestroy": "HttpStaticFile.close",
    "StaticFileInfo": "HttpStaticFile.info",
    "StaticFileRepresentation": "HttpStaticFile.representation",
    "StaticFileSize": "HttpStaticFile.size",
    "StaticFileTakeFile": "HttpStaticFile.takeFile",
    "StaticFileTakeBody": "HttpStaticFile.takeBody",
    "StaticFileTakeBodyAll": "HttpStaticFile.takeBody",
    "StaticFileTakeMultipartBody": "HttpStaticFile.takeMultipart",
    "StaticServeConfigInit": "HttpStaticMount.defaults HttpStaticMount.defaultIndex HttpStaticMount.open",
    "StaticReplyConfigInit": "HttpStaticFile.replyDefaults",
    "ReplyStatic": "HttpStaticFile.reply",
    "ReplyCompressConfigInit": "HttpReplyCompression.defaults",
    "ReplyCompress": "HttpReplyCompression.encode",
    "ServerReplyCompress": "HttpReplyCompression.encode",
    "ReplyFromStatic": "HttpStaticResponse.reply",
    "ConnRespond": "HttpConnection.respond HttpConnection.reply",
    "ServerMiddlewareCount": "HttpServerRouter.middlewareCount",
    "ServerNext": "HttpNext.proceed",
    "ServerMuxConfigInit": "HttpServerMux.defaults",
    "ServerMuxCreate": "HttpServerMux.open",
    "ServerMuxRef": "HttpServerMux.retain",
    "ServerMuxDestroy": "HttpServerMux.close",
    "ServerMuxHost": "HttpServerMux.setHost",
    "ServerMuxDefault": "HttpServerMux.setDefault",
    "ServerMuxRemove": "HttpServerMux.remove",
    "ServerMuxStats": "HttpServerMux.stats",
    "ServerMuxMatch": "HttpServerMux.lookup HttpMatchedRouter.retain",
    "RouteParam": ("HttpRouteParams.withParam HttpRouteParams.matches HttpRouteParams.value HttpRouteParams.valueInto "
                   "HttpRouteParam.name HttpRouteParam.value HttpRouteParam.size HttpRouteParam.equals"),
    "ServerError": "HttpServer.withError HttpServerControl.error HttpServer.raiseCause",
    "ConnError": ("HttpConnection.error HttpConnectionInfo.error HttpConnectionRef.withError "
                  "HttpConnection.raiseCause HttpConnectionInfo.raiseCause HttpConnectionRef.raiseCause"),
    "ServerRef": "HttpServer.retain HttpServerControl.retain HttpConnectionRef.retainServer",
    "ConnServer": "HttpConnection.server HttpServerControl.retain HttpConnectionRef.retainServer",
    "ConnRequest": "HttpConnection.request HttpRequestView.retain HttpRequestView.retainInto",
    "ServerDestroy": "HttpServer.close",
    "ServerState": "HttpServer.state HttpServerControl.state",
    "ServerStats": "HttpServer.stats HttpServerControl.stats",
    "ServerSecure": "HttpServer.secure",
    "ServerEndpointCount": "HttpServer.endpointCount",
    "ServerStart": ("HttpServer.start HttpServer.startMany "
                     "HttpServer.startEvents HttpServer.startManyEvents"),
    "ServerStartTls": ("HttpServer.startTls HttpServer.startManyTls "
                        "HttpServer.startEventsTls HttpServer.startManyEventsTls"),
    "ServerRouterStart": ("HttpServerRouter.start HttpServerRouter.startMany "
                           "HttpServerRouter.startEvents HttpServerRouter.startManyEvents"),
    "ServerRouterStartTls": ("HttpServerRouter.startTls HttpServerRouter.startManyTls "
                              "HttpServerRouter.startEventsTls HttpServerRouter.startManyEventsTls"),
    "ServerMuxStart": ("HttpServerMux.start HttpServerMux.startMany "
                        "HttpServerMux.startEvents HttpServerMux.startManyEvents"),
    "ServerMuxStartTls": ("HttpServerMux.startTls HttpServerMux.startManyTls "
                           "HttpServerMux.startEventsTls HttpServerMux.startManyEventsTls"),
    "ServerConfigInit": "HttpServer.defaults HttpListenerList.open HttpListenerList.add HttpListenerList.count HttpListenerList.close",
    "ServerNetwork": ("HttpServer.withNetwork HttpServer.retainNetwork HttpServerControl.retainNetwork "
                      "HttpServer.networkStats HttpServerControl.networkStats"),
    "ServerListenerCount": "HttpServer.listenerCount",
    "ServerDrain": "HttpServer.drain",
    "ServerAbort": "HttpServer.abort",
    "ServerWaitAsync": "HttpServer.waitAsync",
    "ConnReply": "HttpConnection.reply",
    "ConnInform": "HttpConnection.inform",
    "ConnReplyBody": "HttpConnection.replyBody",
    "ConnRespondRaw": ("HttpConnection.respondRaw",
                       "Copy a complete bytes response or a NetBytes range before releasing the read span."),
    "ConnRespondRawBody": "HttpConnection.respondRawBody",
    "SseReplyCreate": "openEventReply ReplyJob.events",
    "SseSend": "sendEvent",
    "SseSendEvent": "sendEvent",
    "SseSendComment": "sendComment",
    "StaticPathWrite": "HttpStaticPath.measure HttpStaticPath.writeInto HttpStaticPath.tryWriteInto",
    "StaticResponseBuild": "HttpStaticResponse.measure HttpStaticResponse.build "
                           "HttpStaticResponse.tryBuild HttpStaticResponse.fieldAt",
    "StaticPathConfigInit": "HttpStaticPath.defaults",
    "StaticPathInit": "HttpStaticPath.open",
    "StaticPathMap": "HttpStaticPath.map HttpStaticPath.path",
    "StaticPathFree": "HttpStaticPath.clear HttpStaticPath.close",
    "StaticPlanConfigInit": "HttpStaticPlan.defaults",
    "StaticPlanBuild": "HttpStaticPlan.build",
    "StaticResponseConfigInit": "HttpStaticResponse.defaults",
    "RouteValidate": "HttpRoute.validate",
    "RouterConfigInit": "HttpRouter.defaults HttpServerRouter.defaults",
    "RouterCreate": "HttpRouter.open",
    "RouterDestroy": "HttpRouter.close",
    "RouterAdd": ("HttpRouter.add HttpRouteTable.add",
                  "Use an opaque tag directly or keep the application value in a typed table."),
    "RouteMatch": ("HttpRoute.lookup HttpRoute.tryLookup HttpRoute.tryLookupBytes "
                   "HttpRouteParams.nameAt HttpRouteParams.valueAt"),
    "RouterMethods": ("HttpRouter.methods HttpRouter.tryMethods HttpRouter.tryMethodsBytes "
                      "HttpRouteMethods.at HttpRouteMethods.matches HttpRouteTable.methods "
                      "HttpRouteTable.tryMethods HttpRouteTable.tryMethodsBytes"),
    "RouterMatch": ("HttpRouter.lookup HttpRouter.probe HttpRouter.visit "
                    "HttpRouteTable.lookup HttpRouteTable.probe HttpRouteTable.visit"
                    " HttpRouter.tryProbe HttpRouter.tryProbeBytes HttpRouter.tryVisit HttpRouter.tryVisitBytes "
                    "HttpRouteTable.tryProbe HttpRouteTable.tryProbeBytes "
                    "HttpRouteTable.tryVisit HttpRouteTable.tryVisitBytes",
                    "Return a tag or a table-owned value. MORE preserves the route, flags and capture count."),
    "RouterFreeze": "HttpRouter.freeze",
    "RouterFrozen": "HttpRouter.frozen",
    "RouterCount": "HttpRouter.count",
    "RouterNodes": "HttpRouter.nodes",
    "RouterBytes": "HttpRouter.bytes",
    "ServerRouterCreate": "HttpServerRouter.open",
    "ServerRouterRef": "HttpServerRouter.retain",
    "ServerRouterDestroy": "HttpServerRouter.close",
    "ServerRouterCount": "HttpServerRouter.count",
    "ServerRouterFrozen": "HttpServerRouter.frozen",
    "ServerRouterFreeze": "HttpServerRouter.freeze",
    "ServerRouteEvents": "HttpServerRouter.routeEvents HttpServerRouter.route",
    "ServerLocal": ("HttpServer.localPort HttpServer.withLocal HttpServerControl.withLocal "
                    "HttpServer.localAddress HttpServerControl.localAddress"),
    "ConnRef": "HttpConnection.retainInto HttpConnection.retain HttpConnectionRef.retain HttpConnectionRef.retainInto HttpConnectionSlot.retain",
    "ConnDestroy": "HttpConnectionSlot.close HttpConnectionRef.close",
    **{"Conn" + name: " ".join(kind + "." + name.lower()
                               for kind in ("HttpConnection", "HttpConnectionInfo", "HttpConnectionRef"))
       for name in ("State", "Secure", "Endpoint", "Stats")},
    "ConnLocal": "HttpConnection.withLocal HttpConnection.localAddress HttpConnectionInfo.localAddress HttpConnectionRef.localAddress",
    "ConnRemote": "HttpConnection.withRemote HttpConnection.remoteAddress HttpConnectionInfo.remoteAddress HttpConnectionRef.remoteAddress",
    "ConnRequestBodyPaused": "HttpConnection.requestBodyPaused HttpConnectionSlot.requestBodyPaused HttpConnectionRef.requestBodyPaused",
    "ConnResumeRequestBody": "HttpConnection.resumeRequestBody HttpConnectionSlot.resumeRequestBody HttpConnectionRef.resumeRequestBody",
    "ConnClose": "HttpConnection.close HttpConnectionSlot.closeConnection HttpConnectionRef.closeConnection",
    "ConnAbort": "HttpConnection.abort HttpConnectionSlot.abortConnection HttpConnectionRef.abortConnection",
    "ConnSetRequestBodyLimit": "HttpConnection.setRequestBodyLimit",
    "ConnPauseRequestBody": "HttpConnection.pauseRequestBody",
}
LIMITED = {
    "ConnUpgrade": ("HttpConnection.upgrade", "Reply and Worker-local TCP or TLS event handoff."),
    "ConnUpgradeRaw": ("HttpConnection.upgradeRaw", "Raw final response and Worker-local event handoff."),
    "ConnUpgradeResponse": ("HttpConnection.upgradeBody", "Builds and transfers a tunnel plan from a known-length wire body."),
    "UpgradeAbort": ("HttpTunnelEvent.abort", "Consumes the active transport in the current tunnel callback."),
    "BodyFileAdopt": ("HttpFileSource.takeBody HttpFileSource.openBody", "Direct and root-relative opens or static file transfer. Ranges checked against the opened file."),
    "StaticMultipartBodyAdopt": ("HttpFileSource.takeMultipart HttpFileSource.openMultipart", "Direct and root-relative opens or static file transfer. Complete length from the same handle."),
    "ServerUseOwned": ("HttpServerRouter.use", "The router keeps the closure and invokes an optional release."),
    "ServerRouterDispatch": ("HttpServerRouter.dispatch", "Complete request on the current connection Worker."),
    "ConnRespondFuture": ("HttpConnection.respondFuture ReplyQueue.submit",
                          "File and static Reply futures or queue-owned jobs on a complete request. No arbitrary promise values."),
    "ConnRespondRawRef": ("HttpConnection.respondRawRef HttpConnection.respondRawRange",
                         "Retains immutable bytes or a nonempty byte range. Custom release functions are not exposed."),
    "ConnRespondRawRefs": ("respondRawRefs HttpConnection.respondRawParts",
                          "Ordered bytes or header with a body range. Custom release functions are not exposed."),
    "ConnRespondRawTake": ("HttpConnection.respondRawTake", "Transfers a Buffer allocation only on acceptance."),
    "ConnTcp": ("HttpConnection.tcp HttpConnection.tcpStats",
                "Read-only stream observations, addresses and statistics. HTTP retains transport control."),
    "ConnWorker": ("HttpConnection.worker HttpConnection.workerStats",
                   "Worker index, current-thread check and statistics. No command or timer submission."),
    "ConnTls": ("HttpConnection.tls", "Read-only session, state, buffering and error observations."),
}
INTERNAL = {
    "ServerEventsInit": ("HttpServer.start HttpServer.startTls", "Initializes the service callback table."),
    "ServerRouteEventsInit": ("HttpServerRouter.route HttpServerRouter.routeEvents", "Initializes the event table."),
    "ServerTlsConfigInit": ("HttpServer.startTls HttpServerRouter.startTls", "Initializes the TLS snapshot."),
}


def sha(data):
    return hashlib.sha256(data).hexdigest()


def exported_constants(xl):
    values = {}
    for line in xl.splitlines():
        if not line.strip().startswith("export const "):
            continue
        match = re.fullmatch(r"export const (?:c_u?int|c_size|uint64) ([A-Z]\w*) = (-?\d+)", line.strip())
        if not match or match[1] in values:
            raise ValueError(f"unsupported or repeated xhttp-server constant: {line}")
        values[match[1]] = int(match[2])
    if not values:
        raise ValueError("no xhttp-server constants found")
    return values


def constant_probe(xl):
    lines = ['#include "xlang_http_service.h"']
    for name, value in exported_constants(xl).items():
        lines.append(f'_Static_assert((long long){name} == {value}, "{name}");')
    return "\n".join(lines) + "\n"


def declarations(xrt):
    baseline = json.loads(BASELINE.read_bytes())
    revision = baseline["revision"]
    header = baseline["products"][PRODUCT]["declarationHeader"]
    blob = read_blobs(xrt, revision, [header["path"]])[header["path"]]
    if sha(blob) != header["sha256"]:
        raise ValueError("upstream declaration header differs from the lock")
    data = dict(product=PRODUCT, revision=revision, header=header, **inventory(blob.decode("utf-8")))
    index = json.loads(DEFAULT_OUT.read_bytes())
    if sha(render(data)) != index["products"][PRODUCT]["inventorySha256"]:
        raise ValueError("stale xhttp-server inventory")
    return baseline, data


def probe(data, constants):
    return declaration_probe(data, constants, include='#include "xlang_http_service.h"', api="XHTTP_SERVER_API")


def language_source(sources):
    return "\n".join(sources[key] for key in ADAPTERS if key.endswith(".xl"))


def owned_shortcuts(header, sources, members):
    """Report borrowed-data helpers separately from direct C references.
    Compare their pinned definitions with the owning registration paths.
    """
    def compact(code):
        # Keep whitespace inside HTTP method literals significant.
        return re.sub(r'"(?:\\.|[^"\\])*"|\s+', lambda m: m[0] if m[0].startswith('"') else "", code)

    actual = compact(header)
    bridge = compact(sources["include/xlang_http_mux.h"])
    service = compact(sources["native/server.c"])
    middleware = compact(sources["native/mux.c"])
    if ("boolxrtHttpServerRoute(xhttpserverrouter*pRouter,xstrviewMethod,xstrviewPattern,"
        "xhttpserverrouteprocpHandler,ptrpData){"
        "xhttpserverrouteeventsEvents;xrtHttpServerRouteEventsInit(&Events);"
        "Events.Request=pHandler;Events.Data=pData;returnxrtHttpServerRouteEvents("
        "pRouter,Method,Pattern,&Events);}" not in actual or
            "xrtHttpServerRouteEvents(router,method,pattern,&events)" not in service or
            "events.Release=handlers->Release?releaseRouteEvents:releaseRoute;" not in service):
        raise ValueError("check owned route registration")
    if ("boolxrtHttpServerUse(xhttpserverrouter*pRouter,xhttpservermiddlewareprocpMiddleware,ptrpData){"
        "returnxrtHttpServerUseOwned(pRouter,pMiddleware,pData,NULL);}" not in actual or
            "xrtHttpServerUseOwned(router,dispatchMiddleware,entry,releaseMiddleware)" not in middleware):
        raise ValueError("check owned middleware registration")
    shortcuts = {"Route": "route", "Use": "use"}
    for method, verb in (("Get", "GET"), ("Post", "POST"), ("Put", "PUT"),
                         ("Patch", "PATCH"), ("Delete", "DELETE"), ("Any", "*")):
        signature = (f'boolxrtHttpServer{method}(xhttpserverrouter*pRouter,xstrviewPattern,'
                     'xhttpserverrouteprocpHandler,ptrpData){')
        forwarding = f'returnxrtHttpServerRoute(pRouter,XRT_STR_LITERAL("{verb}"),Pattern,pHandler,pData);'
        adapter = (f'boolxl6HttpServer{method}(xhttpserverrouter*router,xstrviewpattern,'
                   'XL6HttpRouteHandlerhandler,void*data,constXL6HttpServiceOwner*owner){')
        owning = f'returnxl6HttpServerRoute(router,XRT_STR_LITERAL("{verb}"),pattern,handler,data,owner);'
        if signature + forwarding + "}" not in actual or adapter + owning + "}" not in bridge:
            raise ValueError(f"check owned {method} registration")
        shortcuts[method] = method.lower()
    result = {}
    for native, member in shortcuts.items():
        public = "HttpServerRouter." + member
        symbol = "xl6HttpServer" + native
        if public not in members or not re.search(
                rf'extern "{symbol}" [^\n]*@c_owned_callback[^\n]*func {member}\(', sources["src/server.xl"]):
            raise ValueError(f"missing owned handler for {public}")
        result["xrtHttpServer" + native] = {
            "status": "equivalent", "members": [public],
            "scope": "Retains the language closure via " +
                     ("xrtHttpServerUseOwned" if native == "Use" else "xrtHttpServerRouteEvents")}
    return result


def check_tunnel_sends(sources):
    """Both input forms must report the exact byte count accepted by the transport."""
    xl = sources["src/upgrade.xl"]
    for name, view, index, args in (
        ("xl6HttpTunnelSend", "@c_bytes_view(0)", 2, "bytes data"),
        ("xl6HttpTunnelSendBuffer", '@c_span(0,"const void*","size_t")', 5,
         "Buffer data, int size=-1, int offset=0"),
    ):
        expected = (f'extern "{name}" @no_raise {view} @c_outputs(-1,{index}) '
                    f'func send({args}) as (c_int,c_size)')
        if xl.count(expected) != 1:
            raise ValueError(f"missing tunnel send overload for {name}")


def check_raw_copy(sources):
    """The shared method name alone cannot prove that both inputs are available."""
    xl = sources["src/server.xl"]
    for symbol, args in (
        ("xl6HttpRawCopy", "bytes wire, c_uint flags=0"),
        ("xl6HttpRawNet", "NetBytes wire, c_uint flags=0, int size=-1, int offset=0"),
    ):
        binding = f'extern "{symbol}" @header("xlang_http_wire.h") @no_raise '
        if symbol == "xl6HttpRawCopy":
            binding += "@c_bytes_view(0) "
        if xl.count(f"{binding}func respondRaw({args}) as c_int") != 1:
            raise ValueError(f"missing raw response overload for {symbol}")
    code = re.sub(r"//[^\n]*|/\*.*?\*/", "", sources["native/wire.c"], flags=re.S)
    body = re.search(r"^int xl6HttpRawNet\([^{;]+\)\s*\{(.*?)^\}", code, re.M | re.S)
    text = "".join(body[1].split()) if body else ""
    steps = ("xl6NativeHandleAccessBeginV1(handle,xl6NetBytesHandlePolicyV1Get(),"
             "XL6_NATIVE_HANDLE_ACCESS_READ_SPAN_V1,&access)",
             "xrtNetBytesView(access.raw)", "xl6HttpRawCopy(connection,view,flags)",
             "xl6NativeHandleAccessEndV1(&access)")
    for step in steps:
        if step not in text:
            raise ValueError(f"missing NetBytes response step {step}")
        text = text.split(step, 1)[1]


def language_functions(functions, sources, implementation):
    check_tunnel_sends(sources)
    check_raw_copy(sources)
    for entry, signature in (
        ("xl6HttpSourceOpen", "open(TaskPool pool, string path)"),
        ("xl6HttpSourceOpenIn", "open(TaskPool pool, FileRoot directory, string path)"),
        ("xl6HttpOpenBody", "openBody(TaskPool pool, FileRoot directory, string path)"),
        ("xl6HttpOpenBodyRange", "openBody(TaskPool pool, FileRoot directory, string path, uint64 offset, uint64 length)"),
        ("xl6HttpOpenMultipart", "openMultipart(TaskPool pool, FileRoot directory, string path, Buffer ranges, "
                                 "c_size count, string contentType, string boundary)"),
        ("xl6HttpAdoptAll", "takeBody()"),
        ("xl6HttpAdoptRange", "takeBody(uint64 offset, uint64 length)"),
    ):
        if not re.search(r'extern "' + entry + r'" [^\n]*func ' + re.escape(signature), sources["src/files.xl"]):
            raise ValueError("missing HttpFileSource overload: " + entry)
    for entry, signature in (
        ("xl6HttpMountStartShared", "startShared()"),
        ("xl6HttpSiteServe", "serve(HttpConnection connection)"),
        ("xl6HttpSiteServeShared", "serve(TaskPool pool, HttpConnection connection)"),
        ("xl6HttpSiteOpenShared", "openFile(TaskPool pool, string path)"),
        ("xl6HttpSiteReplyShared", "reply(TaskPool pool, HttpRequestView request)"),
        ("xl6HttpSiteReplySharedOwned", "reply(TaskPool pool, xhttp.HttpServerRequest request)"),
    ):
        if not re.search(r'extern "' + entry + r'" [^\n]*func ' + re.escape(signature), sources["src/mount.xl"]):
            raise ValueError("missing HttpStaticSite.serve or related overload: " + entry)
    xl = language_source(sources)
    if not re.search(r'extern "xl6HttpEventSetOpen" [^\n]*func open\(HttpServerRequestHandler\? request=null,', xl):
        raise ValueError("the service event set must allow native fallback handling")
    members = set()
    for owner, body in re.findall(r'^export (?:extern "[^"]+" )?class (\w+)[^\n]*\n(.*?)^end$', xl, re.M | re.S):
        for name in re.findall(r'^\s*(?:static )?extern [^\n]*? (?:get|func) (\w+)\(', body, re.M):
            members.add(owner + "." + name)
        if owner == "HttpRouteTable" and re.search(r"(?m)^export class HttpRouteTable<T>$", xl):
            for name in re.findall(r"^    func (\w+)\(", body, re.M):
                members.add(owner + "." + name)
    members.update(re.findall(r'^export (?:extern "[^"]+" [^\n]*?|"[\w]+" )?func (\w+)\(', xl, re.M))
    refs = set()
    for path, source in sources.items():
        if path.endswith(".xl"):
            refs.update(re.findall(r'\bextern "(xrtHttp\w+)"', source))
        else:
            code = re.sub(r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\])*"', ' ', source, flags=re.S)
            refs.update(re.findall(r'\bxrtHttp\w+\b', code))
    used = {}
    for status, mappings in (("mapped", MAPPED), ("limited", LIMITED), ("internal", INTERNAL)):
        for suffix, entry in mappings.items():
            name = "xrtHttp" + suffix
            xl_names, note = (entry, None) if isinstance(entry, str) else entry
            missing = set(xl_names.split()) - members
            if missing or name in used:
                raise ValueError(f"{name}: missing members {sorted(missing)} or duplicate mapping")
            used[name] = {"status": status, "members": xl_names.split()}
            if note:
                used[name]["scope"] = note
    delta = set(used) ^ (refs & functions.keys())
    if delta:
        raise ValueError(f"review service adapter references: {sorted(delta)}")
    shortcuts = owned_shortcuts(implementation, sources, members)
    if shortcuts.keys() - functions.keys() or shortcuts.keys() & used.keys():
        raise ValueError("unexpected direct reference or missing borrowed callback helper")
    used.update(shortcuts)
    return {name: used.get(name, {"status": "unmapped"}) for name in functions}


def network_aliases(sources):
    for header, native, record in (
            ("service", "xnetstreamconfig", "XL6HttpServerStreamConfig"),
            ("wire", "xnetaddr", "XL6HttpServerAddress"),
            ("wire", "xnetworkerstats", "XL6HttpServerWorkerStats")):
        if f"typedef {native} {record};" not in sources[f"include/xlang_http_{header}.h"].splitlines():
            raise ValueError(f"check server network alias {record}")
    if 'extern "XL6HttpServerAddress" struct HttpAddress ' not in sources["src/wire.xl"]:
        raise ValueError("check server address type")


def listener_overloads(xl):
    for target in ("Service", "ServerRouter", "ServerMux"):
        for suffix in ("", "Tls", "TlsWithOptions", "Events", "EventsTls", "EventsTlsWithOptions"):
            symbol = f"xl6Http{target}StartMany{suffix}"
            original = re.findall(rf'^ +(?:static )?extern "{symbol}" .+$', xl, re.M)
            if len(original) != 1 or "NetAddressList addresses" not in original[0]:
                raise ValueError(f"missing address list overload for {symbol}")
            listed = original[0].replace("StartMany", "StartListed").replace(
                "NetAddressList addresses", "HttpListenerList listeners")
            index = 1 if target == "Service" else 2
            if listed.replace("@c_ref(2)", f"@c_const({index}) @c_ref(2)") not in xl.splitlines():
                raise ValueError(f"missing listener list overload for {symbol}")


def listener_fields(xl):
    listener_overloads(xl)
    # These records come from the core SDK and the adapter, outside the extension inventory.
    records = {
        ("XL6HttpServerWorkerStats", "HttpWorkerStats"): (
            "uint64 PostsAccepted", "uint64 PostsRejected", "uint64 PostsExecuted",
            "uint64 TimersAccepted", "uint64 TimersRejected", "uint64 TimersFired",
            "uint64 TimersCancelled", "uint64 TimersClosed", "uint64 TimerErrors",
            "uint64 Events", "uint64 WaitErrors", "uint64 WakeErrors", "uint64 ShutdownStalls",
            "c_uint LastWaitError", "c_int LastWaitSystemCode", "uint64 NodeCacheHits",
            "uint64 NodeCacheMisses", "c_size PendingCommands", "c_size ActiveTimers",
            "c_size NodeCachedBytes"),
        ("xnetstreamstats", "HttpTcpStats"): (
            "c_uint State", "uint64 ReceivedBytes", "uint64 SentBytes", "uint64 ReadEvents",
            "uint64 WriteEvents", "uint64 SendRejected", "c_size BufferedBytes",
            "c_size QueuedBytes", "c_size PeakQueuedBytes", "bool ReadPaused", "bool ReadBlocked",
            "bool ReadEnded", "bool WriteEnded", "bool WriteBackpressured"),
        ("xnetserverstats", "HttpNetworkStats"): (
            "c_uint State", "uint64 Accepted", "uint64 Rejected", "uint64 Errors",
            "c_size Endpoints", "c_size Listeners", "c_size ClosedListeners",
            "c_uint QueuedAccepts", "c_uint PeakQueuedAccepts", "c_uint AcceptWaiters"),
        ("XL6HttpServerStreamConfig", "HttpStreamConfig"): (
            "c_size ReadSize", "c_size ReadLimit", "c_size WriteHighWater", "c_size WriteLowWater",
            "c_size WriteLimit", "int64 ConnectTimeout", "c_uint ReadMode", "bool NoDelay",
            "bool KeepAlive", "c_int SendBuffer", "c_int ReceiveBuffer"),
        ("XL6HttpListenConfig", "HttpListenConfig"): (
            "HttpStreamConfig Stream", "uint64 Affinity", "c_uint AcceptConcurrency", "c_uint AcceptQueueLimit",
            "c_int Backlog", "c_uint Distribution", "bool ReuseAddress", "bool ReusePort",
            "bool ExclusiveAddress", "bool IPv6Only"),
    }
    fields = {}
    for (ctype, name), expected in records.items():
        match = re.search(rf'^export extern "{ctype}" struct {name} [^\n]+\n(.*?)^end$', xl, re.M | re.S)
        if not match or tuple(line.strip() for line in match[1].splitlines()) != expected:
            raise ValueError(f"check field order and types of {name}")
        fields[name] = dict((key, kind) for kind, key in (line.split() for line in expected))
    return fields


def language_types(data, xl):
    """List restricted views and private fields separately from public records."""
    handles = {}
    for ctype, name, lifetime in re.findall(
            r'^export extern "(\w+)\*" class (\w+) [^\n]*?@lifetime\("(\w+)"\)', xl, re.M):
        if ctype in data["aliases"]:
            handles.setdefault(ctype, {})[name] = lifetime
    callbacks = {"xhttpservermiddlewareproc": "HttpMiddleware",
                 "xhttpserverrouteproc": "HttpRouteHandler", "xhttpserverrouteheadersproc": "HttpRouteHeaders",
                 "xhttpserverroutebodyproc": "HttpRouteBody", "xhttpserverrouterreleaseproc": "HttpRouteRelease",
                 "xhttpserverevents.Open": "HttpServerNotification",
                 "xhttpserverevents.Headers": "HttpServerHeaders",
                 "xhttpserverevents.Body": "HttpServerBody",
                 "xhttpserverevents.Close": "HttpServerNotification",
                 "xhttpserverevents.Error": "HttpServerNotification",
                 "xhttpserverevents.Request": "HttpServerRequestHandler",
                 "xhttpserverevents.Shutdown": "HttpServerShutdownHandler"}
    for key, alias in callbacks.items():
        if key not in data["callbacks"] and key not in data["callbackFields"]:
            raise ValueError(f"unknown native callback {key}")
        if not re.search(rf"^export typedef {alias} = func\(", xl, re.M):
            raise ValueError(f"missing callback declaration {alias}")
    projections = {
        "xhttpserverconfig": {"Network": "NetAddress or NetAddressList with Listen, or per-endpoint HttpListenerList, plus AcceptQueueLimit, SharedPort and ReusePort"},
        "xhttpstaticpathconfig": {"Mount": "decoded mount", "Flags": "raw flags"},
        "xhttpstaticpath": {"Path": "HttpStaticPath.path copies bytes", "Size": "HttpStaticPath.size",
                            "Matched": "HttpStaticPath.matched", "TrailingSlash": "HttpStaticPath.trailingSlash"},
        "xhttpstaticserveconfig": {"Path": "prefix and flags", "Reply": "plan, contentType, cacheControl and boundary",
                                   "Indexes": "HttpStaticMount.defaultIndex", "IndexCount": "HttpStaticMount.defaults"},
        "xhttpstaticreplyconfig": {"Plan": "HttpStaticPlanConfig", "ContentType": "contentType",
                                   "CacheControl": "cacheControl", "Boundary": "boundary"},
        "xhttpstaticresponseconfig": {"ContentType": "contentType", "CacheControl": "cacheControl",
                                      "Boundary": "boundary"},
        "xhttpstaticresponse": {"Status": "status", "SendBody": "sendBody", "Multipart": "multipart",
                                "BodyLength": "bodyLength", "ContentType": "contentType", "Boundary": "boundary",
                                "Fields": "fieldAt", "FieldCount": "fieldCount"},
        "xhttprouteparam": {"Name": "HttpRouteParams.nameAt or HttpRouteParam.name",
                             "Value": "HttpRouteParams.value or valueAt or HttpRouteParam.value"},
        "xhttproutermatch": {"Flags": "HttpRouter.lookup flags", "Method": "copied registered method",
                            "Pattern": "copied registered template", "Value": "opaque size_t tag or typed table entry"},
        "xhttpserverevents": {**{field: callbacks["xhttpserverevents." + field] for field in
                                ("Open", "Headers", "Body", "Request", "Close", "Error", "Shutdown")},
                              "Data": "internal"},
        "xhttpserverrouteevents": {"Request": callbacks["xhttpserverrouteproc"],
                                   "Headers": callbacks["xhttpserverrouteheadersproc"],
                                   "Body": callbacks["xhttpserverroutebodyproc"],
                                   "Release": callbacks["xhttpserverrouterreleaseproc"],
                                   "Data": "internal"},
        "xhttpservertlsconfig": {"Handshake": "TlsServerContext", "Stream": "TlsStreamOptions"},
    }
    scalar_types = {"uint16": "c_ushort", "size_t": "c_size", "xhttpserverstate": "c_uint", "xhttpconnstate": "c_uint",
                    "uint32": "c_uint", "int32": "c_int", "xhttpcoding": "c_uint",
                    "xdeflatestrategy": "c_uint", "xhttp1serverconfig": "xhttp.Http1ServerConfig"}
    for record, name in (("xhttpbodyfileconfig", "HttpFileBodyConfig"),
                         ("xhttpreplycompressconfig", "HttpReplyCompressConfig"),
                         ("xhttpserverconfig", "HttpServerConfig"), ("xhttpserverstats", "HttpServerStats"),
                         ("xhttpservermuxconfig", "HttpMuxConfig"), ("xhttpservermuxstats", "HttpMuxStats"),
                         ("xhttpconnstats", "HttpConnectionStats"), ("xhttprouterconfig", "HttpRouterConfig"),
                         ("xhttpstaticplanconfig", "HttpStaticPlanConfig"), ("xhttpstaticplan", "HttpStaticPlanData")):
        ctype = "XL6HttpServiceConfig" if name == "HttpServerConfig" else record
        match = re.search(rf'^export extern "{ctype}" struct {name} [^\n]+\n(.*?)^end$', xl, re.M | re.S)
        fields = projections.setdefault(record, {})
        expected = []
        for field in data["records"][record][0]["fieldDeclarations"]:
            c_type, key = field.split()
            if key not in fields:
                expected.append([scalar_types.get(c_type, c_type), key])
                fields[key] = name + "." + key
        if record == "xhttpserverconfig":
            expected.extend([["c_uint", "AcceptQueueLimit"], ["bool", "SharedPort"], ["bool", "ReusePort"],
                             ["HttpListenConfig", "Listen"]])
        if not match or [s.split() for s in match[1].splitlines()] != expected:
            raise ValueError(f"check field order and types of {name}")
    for name, fields in projections.items():
        actual = {field_name(s) for s in data["records"][name][0]["fieldDeclarations"]}
        if fields.keys() - actual:
            raise ValueError(f"unknown fields in {name}")
    return {"opaqueViews": handles, "callbacks": callbacks, "fields": projections,
            "listenerFields": listener_fields(xl),
            "scope": "Omitted items have no reviewed public mapping. Native route pointers stay private."}


def reject_changes(command, source, out):
    """Require a failed static assertion, never a missing header or syntax error."""
    changes = {
        "route_return": ("bool expected_xrtHttpRouteValidate", "int expected_xrtHttpRouteValidate"),
        "worker_pointer": ("xnetworker* expected_xrtHttpConnWorker", "xnetworker** expected_xrtHttpConnWorker"),
        "router_count": ("size_t expected_xrtHttpServerRouterCount", "uint32 expected_xrtHttpServerRouterCount"),
        "alias": ("struct xhttpconn expected_xhttpconn;", "struct xhttpserver expected_xhttpconn;"),
        "body_callback": ("bool (*expected_xhttpserverroutebodyproc)", "void (*expected_xhttpserverroutebodyproc)"),
        "shutdown_field": ("void (*Shutdown)(xhttpserver*", "void (*Shutdown)(const xhttpserver*"),
        "counter_sign": ("uint64 Requests;", "int64 Requests;"),
        "limits": ("size_t MaxRoutes;\n\tsize_t MaxNodes;", "size_t MaxNodes;\n\tsize_t MaxRoutes;"),
        "enum": ("expected_XHTTP_ROUTE_MORE = 2", "expected_XHTTP_ROUTE_MORE = 3"),
        "timeouts": ("expected_XHTTP_SERVER_ERROR_TIMEOUT_REQUEST,\n\texpected_XHTTP_SERVER_ERROR_TIMEOUT_IDLE,",
                     "expected_XHTTP_SERVER_ERROR_TIMEOUT_IDLE,\n\texpected_XHTTP_SERVER_ERROR_TIMEOUT_REQUEST,"),
        "flag": ("SAME(XHTTP_ROUTER_HEAD_FALLBACK, (UINT32_C(0x00000001)));",
                 "SAME(XHTTP_ROUTER_HEAD_FALLBACK, (UINT32_C(0x00000002)));"),
        "static_limit": ("SAME((long long)XHTTP_STATIC_RESPONSE_MAX_FIELDS, 7);",
                         "SAME((long long)XHTTP_STATIC_RESPONSE_MAX_FIELDS, 8);"),
        "static_plan": ("uint64 SelectedLength;", "int64 SelectedLength;"),
        "capture_flag": ("SAME((long long)XHTTP_ROUTER_ANY_METHOD, 2);",
                         "SAME((long long)XHTTP_ROUTER_ANY_METHOD, 1);"),
        "local_worker": ("XNET_ACCEPT_LOCAL == 1", "XNET_ACCEPT_LOCAL == 0"),
        "probe_read": ("XNET_STREAM_READ_PROBE == 2", "XNET_STREAM_READ_PROBE == 0"),
        "body_policy": ("SAME((long long)XHTTP_SERVER_BODY_STREAM, 1);",
                        "SAME((long long)XHTTP_SERVER_BODY_STREAM, 2);"),
    }
    env = dict(os.environ, LC_ALL="C")
    evidence = {}
    for name, (before, after) in changes.items():
        if before not in source:
            raise ValueError(f"missing server ABI control {name}")
        path = out / (name + ".c")
        path.write_bytes(source.replace(before, after, 1).encode())
        result = subprocess.run([*command, path], env=env, capture_output=True, timeout=120)
        (out / (name + ".log")).write_bytes(result.stderr)
        if result.returncode == 0 or b"static assertion failed" not in result.stderr:
            raise ValueError(f"incorrect failure for server ABI control {name}")
        evidence[name] = {"sourceSha256": sha(path.read_bytes()), "diagnosticSha256": sha(result.stderr)}
    return evidence


def run(xrt, sdk, packages, out):
    baseline, data = declarations(xrt)
    package = packages / PRODUCT
    sources = {}
    for relative in ADAPTERS:
        sources[relative] = (package / relative).read_text(encoding="utf-8")
        if sources[relative] != (BINDINGS / PRODUCT / relative).read_text(encoding="utf-8"):
            raise ValueError(f"restage {PRODUCT}/{relative}")
    implementation = (package / "vendor/xhttp-server.h").read_text(encoding="utf-8")
    functions = language_functions(data["functions"], sources, implementation)
    network_aliases(sources)
    xl = language_source(sources)
    types = language_types(data, xl)
    constants = {k: v for k, v in exported_constants(xl).items() if k.startswith("XHTTP_")}
    policies = {"XHTTP_SERVER_BODY_" + key for key in ("BUFFER", "STREAM", "REJECT", "DISCARD")}
    expected = data["enumerators"].keys() | data["macros"].keys() | policies
    delta = constants.keys() ^ expected
    if delta:
        raise ValueError(f"unmatched or missing public XHTTP constants: {sorted(delta)}")
    modules = {}
    for name in ("xhttp", PRODUCT):
        root = packages / name
        digest = sha((root / "vendor" / (name + ".h")).read_bytes())
        if digest != baseline["products"][name]["implementationHeader"]["sha256"]:
            raise ValueError(f"wrong implementation header for {name}")
        artifact = json.loads((root / "xlang.package.json").read_bytes())["artifact"]
        modules.update(dict.fromkeys(artifact["xrtModules"]))
    out.mkdir(parents=True)
    check = out / "surface.c"
    check.write_text(probe(data, constants) + constant_probe(xl), encoding="utf-8", newline="\n")
    includes = [sdk, packages / "xhttp/include", package / "include", packages.parent / "include"]
    command = ["gcc", "-std=gnu11", "-Wall", "-Wextra", "-Werror", "-fsyntax-only",
               *("-D" + name for name in modules), *("-I" + str(path) for path in includes)]
    subprocess.run([*command, check], check=True, timeout=120)
    report = {
        "negative": reject_changes(command, check.read_text(encoding="utf-8"), out),
        "product": PRODUCT, "revision": data["revision"], "inventorySha256": sha(render(data)),
        "scope": "C declarations against the selected header and reviewed language mappings only. No runtime credit.",
        "compiler": subprocess.check_output(["gcc", "--version"], text=True).splitlines()[0],
        "platform": os.name, "sdkSha256": sha((sdk / "xrt.h").read_bytes()), "probeSha256": sha(check.read_bytes()),
        "adapterSha256": {path: sha((package / path).read_bytes()) for path in sources},
        "counts": {section: len(data[section]) for section in ("functions", "callbacks", "callbackFields",
                                                              "aliases", "records", "enumerators", "macros")},
        "fieldCount": sum(len(rows[0].get("fieldDeclarations", [])) for rows in data["records"].values()),
        "languageFunctions": functions, "byStatus": dict(Counter(r["status"] for r in functions.values())),
        "languageConstants": {k: v for k, v in constants.items() if k not in policies},
        "xhttpBodyPolicies": {k: constants[k] for k in policies}, "languageTypes": types,
    }
    (out / "report.json").write_bytes(render(report))
    print(out / "report.json", report["byStatus"])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for flag in ("xrt", "sdk", "package-root", "out"):
        parser.add_argument("--" + flag, type=Path, required=True)
    args = parser.parse_args()
    try:
        run(args.xrt.resolve(), args.sdk.resolve(), args.package_root.resolve(), args.out.resolve())
    except (ValueError, OSError, KeyError, subprocess.SubprocessError) as error:
        parser.exit(1, f"xhttp-server surface check failed: {error}\n")


if __name__ == "__main__":
    main()
