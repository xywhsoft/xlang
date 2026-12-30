from collections import Counter
import re
import unittest

from check_xhttp_server_surface import (
    ADAPTERS, BINDINGS, INTERNAL, LIMITED, MAPPED, PRODUCT, constant_probe, field_name, language_functions,
    language_source, listener_fields, network_aliases, probe,
)
from inventory_xrt_extlibs import inventory


class ServiceSurfaceTests(unittest.TestCase):
    def setUp(self):
        self.sources = {name: (BINDINGS / PRODUCT / name).read_text(encoding="utf-8") for name in ADAPTERS}
        self.names = dict.fromkeys("xrtHttp" + key for key in [
            *MAPPED, *LIMITED, *INTERNAL, "UnreviewedHandler", "ServerUse", "ServerRoute",
            "ServerGet", "ServerPost", "ServerPut", "ServerPatch", "ServerDelete", "ServerAny"])
        self.implementation = (BINDINGS / PRODUCT / "vendor/xhttp-server.h").read_text(encoding="utf-8")

    def test_client_and_server_can_share_include_search_path(self):
        def headers(package):
            return {p.name.casefold() for p in (BINDINGS / package / "include").glob("*.h")}

        client, server = headers("xhttp-client"), headers(PRODUCT)
        self.assertIn("xlang_http_upgrade.h", client)
        self.assertIn("xlang_http_tunnel.h", server)
        self.assertFalse(client & server)

    def test_readme_counts_match_the_reviewed_server_surface(self):
        names = {name: decl for name, decl in self.names.items() if name != "xrtHttpUnreviewedHandler"}
        rows = language_functions(names, self.sources, self.implementation)
        counts = Counter(row["status"] for row in rows.values())
        self.assertNotIn("unmapped", counts)
        guide = (BINDINGS / PRODUCT / "README.md").read_text(encoding="utf-8")
        table = re.findall(r"^\| `(mapped|limited|internal|equivalent)` \| (\d+) \|", guide, re.MULTILINE)
        self.assertCountEqual(table, [(key, str(value)) for key, value in counts.items()])
        self.assertIn(f"按上游函数名统计 {len(rows)} 个入口", guide)

    def test_structured_connection_and_service_errors(self):
        rows = language_functions(self.names, self.sources, self.implementation)
        for name in ("ServerError", "ConnError"):
            self.assertEqual(rows["xrtHttp" + name]["status"], "mapped")
        self.assertIn("HttpConnectionRef.withError", rows["xrtHttpConnError"]["members"])
        self.assertIn("HttpServerControl.error", rows["xrtHttpServerError"]["members"])
        self.sources["src/wire.xl"] = self.sources["src/wire.xl"].replace("func withError(", "func removed(")
        with self.assertRaisesRegex(ValueError, "HttpConnectionRef.withError"):
            language_functions(self.names, self.sources, self.implementation)

    def test_publish_retained_connection_outside_the_worker(self):
        rows = language_functions(self.names, self.sources, self.implementation)
        members = rows["xrtHttpConnRef"]["members"]
        self.assertIn("HttpConnection.retainInto", members)
        self.assertIn("HttpConnectionRef.retainInto", members)
        name = "src/wire.xl"
        self.sources[name] = self.sources[name].replace("func retainInto(", "func removed(")
        with self.assertRaisesRegex(ValueError, "HttpConnectionRef.retainInto"):
            language_functions(self.names, self.sources, self.implementation)

    def test_named_capture_requires_scoped_name_and_value(self):
        rows = language_functions(self.names, self.sources, self.implementation)
        entry = rows["xrtHttpRouteParam"]
        self.assertEqual(entry["status"], "mapped")
        self.assertIn("HttpRouteParam.value", entry["members"])
        self.assertIn("HttpRouteParam.name", entry["members"])
        self.assertIn("HttpRouteParams.valueInto", entry["members"])
        name = "src/server.xl"
        self.sources[name] = self.sources[name].replace("func withParam(", "func removed(")
        with self.assertRaisesRegex(ValueError, "HttpRouteParams.withParam"):
            language_functions(self.names, self.sources, self.implementation)

    def test_typed_route_bindings(self):
        rows = language_functions(self.names, self.sources, self.implementation)
        self.assertIn("HttpRouteTable.add", rows["xrtHttpRouterAdd"]["members"])
        self.assertEqual(rows["xrtHttpRouterMatch"]["status"], "mapped")
        self.assertEqual(rows["xrtHttpRouterMatch"]["members"][3:6],
                         ["HttpRouteTable.lookup", "HttpRouteTable.probe", "HttpRouteTable.visit"])
        name = "src/server.xl"
        self.sources[name] = self.sources[name].replace("func add(string method, string pattern, T value)",
                                                       "private func add(string method, string pattern, T value)")
        with self.assertRaisesRegex(ValueError, "HttpRouteTable.add"):
            language_functions(self.names, self.sources, self.implementation)

    def test_route_input_status_and_method_comparison(self):
        rows = language_functions(self.names, self.sources, self.implementation)
        for name in ("xrtHttpRouteMatch", "xrtHttpRouterMethods"):
            self.assertEqual(rows[name]["status"], "mapped")
        tried = [f"{owner}.{method}" for owner in ("HttpRouter", "HttpRouteTable")
                 for method in ("tryProbe", "tryProbeBytes", "tryVisit", "tryVisitBytes")]
        self.assertEqual(rows["xrtHttpRouterMatch"]["members"][6:], tried)
        for member in (*tried, "HttpRoute.tryLookup", "HttpRoute.tryLookupBytes", "HttpRouter.tryMethods",
                       "HttpRouteTable.tryMethodsBytes", "HttpRouteMethods.matches"):
            with self.subTest(member=member):
                source = self.sources.copy()
                owner, method = member.split(".")
                text = source["src/server.xl"]
                suffix = {"HttpRouteTable": "<", "HttpRoute": "\n"}.get(owner, " ")
                start = text.index("class " + owner + suffix)
                source["src/server.xl"] = text[:start] + text[start:].replace("func " + method + "(", "func removed(", 1)
                with self.assertRaisesRegex(ValueError, member):
                    language_functions(self.names, source, self.implementation)

    def test_numeric_route_lookup_is_required(self):
        rows = language_functions(self.names, self.sources, self.implementation)
        self.assertEqual(rows["xrtHttpRouterMatch"]["members"][:3],
                         ["HttpRouter.lookup", "HttpRouter.probe", "HttpRouter.visit"])
        name = "src/server.xl"
        self.sources[name] = self.sources[name].replace("func probe(", "func removed(")
        with self.assertRaisesRegex(ValueError, "HttpRouter.probe"):
            language_functions(self.names, self.sources, self.implementation)

    def test_internal_and_partial(self):
        self.sources["native/server.c"] += '\n// xrtHttpUnreviewedHandler()\n/* xrtHttpUnreviewedHandler */\n"xrtHttpUnreviewedHandler"'
        rows = language_functions(self.names, self.sources, self.implementation)
        self.assertEqual(rows["xrtHttpUnreviewedHandler"]["status"], "unmapped")
        self.assertEqual(rows["xrtHttpConnRespond"]["status"], "mapped")
        for target in ("Server", "ServerRouter", "ServerMux"):
            for suffix in ("", "Tls"):
                row = rows[f"xrtHttp{target}Start{suffix}"]
                self.assertEqual(row["status"], "mapped")
                self.assertIn(f"Http{target}.startManyEvents{suffix}", row["members"])
        self.assertEqual(rows["xrtHttpServerRef"]["members"],
                         ["HttpServer.retain", "HttpServerControl.retain", "HttpConnectionRef.retainServer"])
        self.assertEqual(rows["xrtHttpServerRouteEvents"]["status"], "mapped")
        self.assertEqual(rows["xrtHttpConnResumeRequestBody"]["status"], "mapped")

    def test_configurable_event_reply(self):
        rows = language_functions(self.names, self.sources, self.implementation)
        self.assertEqual(rows["xrtHttpSseReplyCreate"],
                         {"status": "mapped", "members": ["openEventReply", "ReplyJob.events"]})
        name = "src/server.xl"
        self.sources[name] = self.sources[name].replace("func openEventReply(", "func other(")
        with self.assertRaisesRegex(ValueError, "openEventReply"):
            language_functions(self.names, self.sources, self.implementation)

    def test_verb_whitespace_is_not_ignored(self):
        name = "include/xlang_http_mux.h"
        self.sources[name] = self.sources[name].replace('XRT_STR_LITERAL("GET")', 'XRT_STR_LITERAL("GET ")')
        with self.assertRaisesRegex(ValueError, "owned Get registration"):
            language_functions(self.names, self.sources, self.implementation)

    def test_retaining_callback_views(self):
        rows = language_functions(self.names, self.sources, self.implementation)
        for key, method in (("ConnServer", "HttpServerControl.retain"), ("ConnRequest", "HttpRequestView.retain")):
            self.assertEqual(rows["xrtHttp" + key]["status"], "mapped")
            self.assertIn(method, rows["xrtHttp" + key]["members"])
        self.sources["src/server.xl"] = self.sources["src/server.xl"].replace(
            "func retain() as xhttp.HttpServerRequest", "func lost() as xhttp.HttpServerRequest")
        with self.assertRaisesRegex(ValueError, "HttpRequestView.retain"):
            language_functions(self.names, self.sources, self.implementation)

    def test_independent_connection_references(self):
        rows = language_functions(self.names, self.sources, self.implementation)
        for suffix, method in (("Ref", "retain"), ("Destroy", "close"), ("Endpoint", "endpoint"),
                               ("State", "state"), ("Secure", "secure"), ("Stats", "stats")):
            row = rows["xrtHttpConn" + suffix]
            self.assertEqual(row["status"], "mapped")
            self.assertIn("HttpConnectionRef." + method, row["members"])
        self.sources["src/wire.xl"] = self.sources["src/wire.xl"].replace("func retain(", "func lost(")
        with self.assertRaisesRegex(ValueError, "HttpConnectionRef.retain"):
            language_functions(self.names, self.sources, self.implementation)

    def test_retained_controls_and_listener_address(self):
        rows = language_functions(self.names, self.sources, self.implementation)
        for suffix, method in (("RequestBodyPaused", "requestBodyPaused"), ("ResumeRequestBody", "resumeRequestBody"),
                               ("Close", "closeConnection"), ("Abort", "abortConnection")):
            row = rows["xrtHttpConn" + suffix]
            self.assertEqual(row["status"], "mapped")
            self.assertIn("HttpConnectionSlot." + method, row["members"])
            self.assertIn("HttpConnectionRef." + method, row["members"])
        self.assertEqual(rows["xrtHttpServerLocal"]["members"],
                         ["HttpServer.localPort", "HttpServer.withLocal", "HttpServerControl.withLocal",
                          "HttpServer.localAddress", "HttpServerControl.localAddress"])
        for key, method in (("ConnLocal", "localAddress"), ("ConnRemote", "remoteAddress")):
            members = rows["xrtHttp" + key]["members"]
            self.assertIn("HttpConnection." + method, members)
            self.assertIn("HttpConnectionInfo." + method, members)

    def test_wire_and_sse_surface(self):
        rows = language_functions(self.names, self.sources, self.implementation)
        self.assertEqual(rows["xrtHttpConnInform"]["members"], ["HttpConnection.inform"])
        self.assertEqual(rows["xrtHttpConnRespondRawRef"]["members"],
                         ["HttpConnection.respondRawRef", "HttpConnection.respondRawRange"])
        self.assertEqual(rows["xrtHttpConnRespondRawRefs"]["members"],
                         ["respondRawRefs", "HttpConnection.respondRawParts"])
        self.assertEqual(rows["xrtHttpConnRespondFuture"]["members"], ["HttpConnection.respondFuture", "ReplyQueue.submit"])
        self.assertEqual(rows["xrtHttpSseSendEvent"]["members"], ["sendEvent"])
        self.sources["src/wire.xl"] = self.sources["src/wire.xl"].replace(
            "export func respondRawRefs(", "func respondRawRefs(")
        with self.assertRaisesRegex(ValueError, "respondRawRefs"):
            language_functions(self.names, self.sources, self.implementation)

    def test_tunnel_handoff(self):
        rows = language_functions(self.names, self.sources, self.implementation)
        self.assertEqual(rows["xrtHttpConnUpgradeResponse"]["members"], ["HttpConnection.upgradeBody"])
        self.assertEqual(rows["xrtHttpConnUpgradeRaw"]["members"], ["HttpConnection.upgradeRaw"])
        self.assertEqual(rows["xrtHttpConnUpgrade"]["members"], ["HttpConnection.upgrade"])
        self.assertEqual(rows["xrtHttpUpgradeAbort"]["members"], ["HttpTunnelEvent.abort"])
        self.sources["src/upgrade.xl"] = self.sources["src/upgrade.xl"].replace("func abort(", "func hidden(")
        with self.assertRaisesRegex(ValueError, "HttpTunnelEvent.abort"):
            language_functions(self.names, self.sources, self.implementation)

    def test_static_defaults_include_indexes(self):
        rows = language_functions(self.names, self.sources, self.implementation)
        self.assertEqual(rows["xrtHttpStaticServeConfigInit"]["status"], "mapped")
        self.sources["src/mount.xl"] = self.sources["src/mount.xl"].replace("func defaultIndex(", "func hidden(")
        with self.assertRaisesRegex(ValueError, "HttpStaticMount.defaultIndex"):
            language_functions(self.names, self.sources, self.implementation)

    def test_shared_site_overloads(self):
        for name in ("xl6HttpMountStartShared", "xl6HttpSiteServeShared", "xl6HttpSiteOpenShared",
                     "xl6HttpSiteReplyShared", "xl6HttpSiteReplySharedOwned"):
            with self.subTest(name=name):
                sources = dict(self.sources)
                sources["src/mount.xl"] = sources["src/mount.xl"].replace(f'"{name}"', '"missing"')
                with self.assertRaisesRegex(ValueError, name):
                    language_functions(self.names, sources, self.implementation)

    def test_static_site_gate(self):
        rows = language_functions(self.names, self.sources, self.implementation)
        self.assertEqual(rows["xrtHttpStaticFileFuture"]["members"], ["HttpStaticSite.openFile", "HttpStaticMount.openFile"])
        self.assertEqual(rows["xrtHttpReplyStaticFuture"]["members"], ["HttpStaticSite.reply", "HttpStaticMount.reply"])
        for name in ("StaticFileFuture", "ReplyStaticFuture", "StaticFileOpen", "ConnStatic"):
            self.assertEqual(rows["xrtHttp" + name]["status"], "mapped")
        self.assertEqual(rows["xrtHttpConnStatic"]["members"], ["HttpStaticSite.serve"])
        self.sources["src/mount.xl"] = self.sources["src/mount.xl"].replace("func serve(", "func hidden(")
        with self.assertRaisesRegex(ValueError, "HttpStaticSite.serve"):
            language_functions(self.names, self.sources, self.implementation)

    def test_file_future_variants(self):
        rows = language_functions(self.names, self.sources, self.implementation)
        self.assertEqual(rows["xrtHttpBodyFileRangeFuture"]["members"], ["HttpFileBodyFuture.rangeOf"])
        self.assertEqual(rows["xrtHttpReplyFileFuture"]["members"], ["HttpFileReplyFuture.open"])
        self.assertEqual(rows["xrtHttpConnFile"]["members"], ["HttpConnection.sendFile"])
        self.sources["src/server.xl"] = self.sources["src/server.xl"].replace("func sendFileRange(", "func hidden(")
        with self.assertRaisesRegex(ValueError, "HttpConnection.sendFileRange"):
            language_functions(self.names, self.sources, self.implementation)

    def test_direct_file_source(self):
        for name in ("xl6HttpSourceOpen", "xl6HttpSourceOpenIn", "xl6HttpAdoptAll", "xl6HttpAdoptRange",
                     "xl6HttpOpenBody", "xl6HttpOpenBodyRange", "xl6HttpOpenMultipart"):
            with self.subTest(name=name):
                sources = dict(self.sources)
                sources["src/files.xl"] = sources["src/files.xl"].replace(f'"{name}"', '"missing"')
                with self.assertRaisesRegex(ValueError, name):
                    language_functions(self.names, sources, self.implementation)

    def test_static_resource_ownership(self):
        rows = language_functions(self.names, self.sources, self.implementation)
        self.assertEqual(rows["xrtHttpStaticFileTakeFile"]["members"], ["HttpStaticFile.takeFile"])
        self.assertEqual(rows["xrtHttpStaticFileTakeMultipartBody"]["status"], "mapped")
        self.assertEqual(rows["xrtHttpStaticMultipartBodyAdopt"]["status"], "limited")
        self.assertIn("HttpFileSource.openMultipart", rows["xrtHttpStaticMultipartBodyAdopt"]["members"])
        self.assertIn("HttpFileSource.openBody", rows["xrtHttpBodyFileAdopt"]["members"])
        self.sources["src/files.xl"] = self.sources["src/files.xl"].replace("func takeFile(", "func hidden(")
        with self.assertRaisesRegex(ValueError, "HttpStaticFile.takeFile"):
            language_functions(self.names, self.sources, self.implementation)

    def test_compression_and_static_reply(self):
        rows = language_functions(self.names, self.sources, self.implementation)
        self.assertEqual(rows["xrtHttpReplyCompress"]["members"], ["HttpReplyCompression.encode"])
        self.assertEqual(rows["xrtHttpServerReplyCompress"]["members"], ["HttpReplyCompression.encode"])
        self.assertEqual(rows["xrtHttpReplyFromStatic"]["members"], ["HttpStaticResponse.reply"])
        self.sources["src/static.xl"] = self.sources["src/static.xl"].replace("func reply(", "func other(")
        with self.assertRaisesRegex(ValueError, "HttpStaticResponse.reply"):
            language_functions(self.names, self.sources, self.implementation)

    def test_mux_and_middleware(self):
        rows = language_functions(self.names, self.sources, self.implementation)
        self.assertIn("HttpMatchedRouter.retain", rows["xrtHttpServerMuxMatch"]["members"])
        self.assertEqual(rows["xrtHttpServerNext"]["members"], ["HttpNext.proceed"])
        self.assertEqual(rows["xrtHttpServerUse"]["status"], "equivalent")
        self.assertEqual(rows["xrtHttpServerGet"]["status"], "equivalent")
        self.assertEqual(rows["xrtHttpServerUseOwned"]["status"], "limited")
        self.sources["native/mux.c"] = self.sources["native/mux.c"].replace(
            "entry, releaseMiddleware)", "entry, NULL)")
        with self.assertRaisesRegex(ValueError, "owned middleware"):
            language_functions(self.names, self.sources, self.implementation)

    def test_borrowed_helper_drift(self):
        for name, description in (("Route", "route"), ("Use", "middleware")):
            header = self.implementation.replace("xrtHttpServer" + name + "(", "removed(")
            with self.assertRaisesRegex(ValueError, "owned " + description):
                language_functions(self.names, self.sources, header)

    def test_verb_drift(self):
        for name in ("Get", "Post", "Put", "Patch", "Delete", "Any"):
            header = self.implementation.replace("xrtHttpServer" + name + "(", "removed(")
            with self.assertRaisesRegex(ValueError, "owned " + name):
                language_functions(self.names, self.sources, header)
        path = "include/xlang_http_mux.h"
        self.sources[path] = self.sources[path].replace('XRT_STR_LITERAL("GET")', 'XRT_STR_LITERAL("PUT")')
        with self.assertRaisesRegex(ValueError, "owned Get"):
            language_functions(self.names, self.sources, self.implementation)

    def test_route_surface(self):
        rows = language_functions(self.names, self.sources, self.implementation)
        self.assertEqual(rows["xrtHttpRouteValidate"]["members"], ["HttpRoute.validate"])
        self.assertEqual(rows["xrtHttpRouterAdd"]["status"], "mapped")
        self.assertIn("HttpRouteMethods.at", rows["xrtHttpRouterMethods"]["members"])
        self.sources["src/server.xl"] = self.sources["src/server.xl"].replace("func validate(", "func other(")
        with self.assertRaisesRegex(ValueError, "HttpRoute.validate"):
            language_functions(self.names, self.sources, self.implementation)

    def test_static_surface(self):
        rows = language_functions(self.names, self.sources, self.implementation)
        self.assertEqual(rows["xrtHttpStaticPlanBuild"]["members"], ["HttpStaticPlan.build"])
        self.assertEqual(rows["xrtHttpStaticPathWrite"]["status"], "mapped")
        self.assertIn("HttpStaticPath.tryWriteInto", rows["xrtHttpStaticPathWrite"]["members"])
        self.assertEqual(rows["xrtHttpStaticResponseBuild"]["status"], "mapped")
        self.assertIn("HttpStaticResponse.tryBuild", rows["xrtHttpStaticResponseBuild"]["members"])
        self.assertIn("HttpStaticResponse.fieldAt", rows["xrtHttpStaticResponseBuild"]["members"])
        self.sources["src/static.xl"] = self.sources["src/static.xl"].replace("func fieldAt(", "func other(")
        with self.assertRaisesRegex(ValueError, "HttpStaticResponse.fieldAt"):
            language_functions(self.names, self.sources, self.implementation)

    def test_network_aliases_preserve_native_types(self):
        network_aliases(self.sources)
        for header, native in (("service", "xnetstreamconfig"), ("wire", "xnetaddr"), ("wire", "xnetworkerstats")):
            path = f"include/xlang_http_{header}.h"
            with self.subTest(header=header), self.assertRaisesRegex(ValueError, "network alias"):
                network_aliases({**self.sources, path: self.sources[path].replace("typedef " + native, "typedef int")})

    def test_worker_stats_uses_a_server_specific_c_name(self):
        xl = language_source(self.sources)
        with self.assertRaisesRegex(ValueError, "HttpWorkerStats"):
            listener_fields(xl.replace('extern "XL6HttpServerWorkerStats"', 'extern "xnetworkerstats"'))

    def test_required_fallback(self):
        self.sources["src/server.xl"] = self.sources["src/server.xl"].replace(
            "HttpServerRequestHandler? request=null", "HttpServerRequestHandler request")
        with self.assertRaisesRegex(ValueError, "native fallback"):
            language_functions(self.names, self.sources, self.implementation)

    def test_listener_overloads(self):
        xl = language_source(self.sources)
        rows = language_functions(self.names, self.sources, self.implementation)
        self.assertEqual(rows["xrtHttpServerConfigInit"]["status"], "mapped")
        for symbol in ("ServiceStartListed", "ServerRouterStartManyTls", "ServerMuxStartListedEventsTlsWithOptions"):
            with self.assertRaisesRegex(ValueError, "list overload"):
                listener_fields(xl.replace(f'"xl6Http{symbol}"', '"missing"'))

    def test_retained_network_and_listener_statistics(self):
        row = language_functions(self.names, self.sources, self.implementation)["xrtHttpServerNetwork"]
        self.assertEqual(row["status"], "mapped")
        self.assertEqual(row["members"], ["HttpServer.withNetwork", "HttpServer.retainNetwork",
                                          "HttpServerControl.retainNetwork", "HttpServer.networkStats",
                                          "HttpServerControl.networkStats"])
        xl = language_source(self.sources)
        fields = listener_fields(xl)["HttpNetworkStats"]
        self.assertEqual(len(fields), 10)
        self.assertEqual(fields["ClosedListeners"], "c_size")
        self.assertIn("XNET_SERVER_CLOSED == 3", constant_probe(xl))
        with self.assertRaisesRegex(ValueError, "HttpNetworkStats"):
            listener_fields(xl.replace("c_uint AcceptWaiters", "uint64 AcceptWaiters"))

    def test_tunnel_sends_need_read_only_input_and_native_written_count(self):
        for old, new in (("send(bytes data)", "send(string data)"),
                         ('"const void*"', '"void*"'), ("@c_outputs(-1,5)", "@c_outputs(-1,4)")):
            with self.subTest(old=old):
                sources = dict(self.sources)
                path = "src/upgrade.xl"
                self.assertIn(old, sources[path])
                sources[path] = sources[path].replace(old, new)
                with self.assertRaisesRegex(ValueError, "tunnel send overload"):
                    language_functions(self.names, sources, self.implementation)

    def test_raw_response_overloads_and_scoped_access(self):
        for path, old, new in (
            ("src/server.xl", "respondRaw(bytes wire", "respondRaw(string wire"),
            ("src/server.xl", "respondRaw(NetBytes wire", "respondRaw(Buffer wire"),
            ("native/wire.c", "xl6NetBytesHandlePolicyV1Get()", "xl6BufferHandlePolicyV1Get()"),
            ("native/wire.c", "xl6HttpRawCopy(connection, view, flags)", "XNET_RESULT_OK"),
            ("native/wire.c", "xl6NativeHandleAccessEndV1(&access)", "true"),
        ):
            with self.subTest(old=old):
                sources = dict(self.sources)
                self.assertIn(old, sources[path])
                sources[path] = sources[path].replace(old, new)
                with self.assertRaisesRegex(ValueError, "raw response overload|NetBytes response step"):
                    language_functions(self.names, sources, self.implementation)

    def test_request_transport_snapshots(self):
        rows = language_functions(self.names, self.sources, self.implementation)
        for kind in ("Tcp", "Worker"):
            row = rows["xrtHttpConn" + kind]
            self.assertEqual(row["status"], "limited")
            self.assertIn("HttpConnection." + kind.lower() + "Stats", row["members"])
        xl = language_source(self.sources)
        fields = listener_fields(xl)
        self.assertEqual(len(fields["HttpWorkerStats"]), 20)
        self.assertEqual(len(fields["HttpTcpStats"]), 14)
        self.assertIn("XTLS_STREAM_OPEN == 2", constant_probe(xl))
        self.assertIn("XNET_STREAM_OPEN == 1", constant_probe(xl))
        with self.assertRaisesRegex(ValueError, "HttpWorkerStats"):
            listener_fields(xl.replace("c_int LastWaitSystemCode", "c_uint LastWaitSystemCode"))
        with self.assertRaisesRegex(ValueError, "HttpTcpStats"):
            listener_fields(xl.replace("bool WriteBackpressured", "c_size WriteBackpressured"))

    def test_listener_template_fields(self):
        xl = language_source(self.sources)
        fields = listener_fields(xl)
        self.assertEqual(fields["HttpListenConfig"]["Affinity"], "uint64")
        self.assertEqual(fields["HttpStreamConfig"]["ReadMode"], "c_uint")
        for field in ("uint64 Affinity", "bool IPv6Only", "c_int SendBuffer", "c_uint ReadMode"):
            with self.assertRaisesRegex(ValueError, "field order"):
                listener_fields(xl.replace(field, "c_size invalid"))

    def test_all_constants_checked_during_staging(self):
        source = constant_probe(language_source(self.sources))
        self.assertIn("XNET_ACCEPT_LOCAL == 1", source)
        self.assertIn("XNET_STREAM_READ_PROBE == 2", source)
        self.assertIn("XHTTP_SERVER_ERROR_TIMEOUT_REQUEST == 11", source)
        self.assertIn("XHTTP_SERVER_ERROR_TIMEOUT_IDLE == 12", source)
        self.assertIn("XHTTP_SERVER_BODY_DISCARD == 3", source)
        self.assertIn("XHTTP_SERVER_RAW_NONE == 0", source)
        self.assertIn("XHTTP_REPLY_COMPRESS_MIN_DEFAULT == 1024", source)
        self.assertIn("XHTTP_BODY_FILE_READ_DEFAULT == 65536", source)
        self.assertIn("XWAIT_OK == 0", source)
        self.assertIn("XHTTP_STATIC_RESPONSE_MAX_FIELDS == 7", source)
        self.assertIn("XHTTP_ROUTER_ANY_METHOD == 2", source)
        self.assertIn("XHTTP_ROUTER_METHOD_NOT_ALLOWED == 3", source)
        for bad in ("", "export const c_int A = B", "export const c_int A = 1\nexport const c_int A = 2"):
            with self.assertRaises(ValueError):
                constant_probe(bad)

    def test_unreviewed_reference(self):
        self.sources["native/server.c"] += "\nxrtHttpUnreviewedHandler(connection, reply);"
        with self.assertRaisesRegex(ValueError, "xrtHttpUnreviewedHandler"):
            language_functions(self.names, self.sources, self.implementation)

    def test_missing_method(self):
        self.sources["src/server.xl"] = self.sources["src/server.xl"].replace("func localPort(", "func other(")
        with self.assertRaisesRegex(ValueError, "HttpServer.localPort"):
            language_functions(self.names, self.sources, self.implementation)

    def test_probe_keeps_pointer_depth_and_offsets(self):
        data = inventory("""typedef struct item item;
typedef int (*receive)(const item**, int);
typedef struct record {
    void (*Done)(const item*);
    int Keys[3];
} record;
typedef enum state { BEFORE = -1, AFTER } state;
XHTTP_SERVER_API int request (const item** value);
""")
        source = probe(data, {"BEFORE": -1})
        self.assertIn("extern int expected_request (const item** value);", source)
        self.assertIn("(*expected_receive)(const item**, int)", source)
        self.assertIn("offsetof(expected_record, Done)", source)
        self.assertIn("__typeof__(((expected_record*)0)->Keys)", source)
        self.assertIn("SAME((long long)BEFORE, -1)", source)
        self.assertIn("expected_AFTER", source)
        self.assertEqual(field_name("const int* Numbers[LEN]"), "Numbers")

    def test_ambiguous_declaration(self):
        data = inventory("XHTTP_SERVER_API int duplicate(void);\nXHTTP_SERVER_API void duplicate(int);")
        with self.assertRaises(ValueError):
            probe(data, {})


if __name__ == "__main__":
    unittest.main()
