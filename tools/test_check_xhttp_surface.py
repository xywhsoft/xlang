"""Check the static XHTTP reachability audit independently of native exports."""

import unittest

from check_xhttp_surface import server_paths, trace


def check(language, native, names):
    return trace({"src/test.xl": language}, native, set(names))


class SurfaceChecks(unittest.TestCase):
    def test_owned_views_only_reach_destructors_through_their_policy(self):
        language = """
export extern "item*" class Item @lifetime("owned") @policy("itemPolicy")
    extern "xl6ForeignViewCloseV1" @c_control(0) func close()
end
"""
        code = "void drop(void* p) { xrtDestroy(p); } Descriptor itemPolicy = { .Destroy = drop };"
        self.assertEqual(check(language, code, ["xrtDestroy"])["xrtDestroy"],
                         ["Item.close", "itemPolicy", "drop", "xrtDestroy"])
        for broken in (language.replace("owned", "callback"), language.replace("export ", ""),
                       language.replace("itemPolicy", "unused"), language.replace("@c_control(0)", ""),
                       language.replace("xl6ForeignViewCloseV1", "unused")):
            with self.assertRaisesRegex(ValueError, "unreachable"):
                check(broken, code, ["xrtDestroy"])

    def test_const_callback_view_preserves_owner(self):
        language = """
export extern "const handshake*" class Request @lifetime("callback") extends Handshake
    extern "makeReply" func reply() as Response
end
"""
        code = "void makeReply(void) { xrtReply(); }"
        self.assertEqual(check(language, code, ["xrtReply"])["xrtReply"][0], "Request.reply")
        with self.assertRaisesRegex(ValueError, "unreachable"):
            check(language.replace("export ", ""), code, ["xrtReply"])

    def test_shared_dispatcher_requires_each_public_constructor(self):
        sources = {"src/demo.xl": """
export class Slot
    extern "connect" func startTcp()
    extern "connect" func startTls()
end
"""}
        code = "void connect(void) { if (tls) xrtTls(); else xrtTcp(); }"
        expected = {"xrtTls", "xrtTcp"}
        required = {"xrtTls": "Slot.startTls", "xrtTcp": "Slot.startTcp"}
        self.assertEqual(trace(sources, code, expected, required)["xrtTls"][0], "Slot.startTls")
        for broken in ('extern "other" func startTls()', ''):
            changed = sources["src/demo.xl"].replace('extern "connect" func startTls()', broken)
            with self.assertRaisesRegex(ValueError, "Slot.startTls"):
                trace({"src/demo.xl": changed}, code, expected, required)

    def test_websocket_overloads_use_distinct_adapters(self):
        language = """
export class Client
    static extern "byUrl" func connect(string url)
    static extern "byRequest" func connect(Request request)
end
"""
        native = """
void dispatch(void) { if (request) xrtWsConnectRequest(); else xrtWsConnect(); }
void byUrl(void) { dispatch(); }
void byRequest(void) { dispatch(); }
"""
        adapters = {"xrtWsConnect": "byUrl", "xrtWsConnectRequest": "byRequest"}
        required = dict.fromkeys(adapters, "Client.connect")
        routes = trace({"client": language}, native, set(adapters), required, adapters)
        for symbol, adapter in adapters.items():
            self.assertEqual(routes[symbol][1], adapter)
            with self.assertRaisesRegex(ValueError, "missing adapter"):
                trace({"client": language.replace(adapter, "other")}, native, set(adapters), required, adapters)
        with self.assertRaisesRegex(ValueError, "unreachable"):
            trace({"client": language}, native.replace("byUrl(void) { dispatch();", "byUrl(void) {"),
                  set(adapters), required, adapters)

    def test_cache_callback_has_public_creator(self):
        language = """
export extern "xhttpcache*" class Cache
    extern "openReadonly" func readOnly() as Cache
end
"""
        backend = """
int readOnlyGet(void) { return xrtHttpCacheGet(); }
int openReadonly(void) {
    static const xhttpcacheops ops = {.Get = readOnlyGet};
    return xrtHttpCacheOpen(&ops);
}
"""
        names = {"xrtHttpCacheOpen", "xrtHttpCacheGet"}
        mapping = check(language, backend, names)
        self.assertEqual(mapping["xrtHttpCacheGet"][0], "Cache.readOnly")
        with self.assertRaisesRegex(ValueError, "xrtHttpCacheGet"):
            check(language, backend.replace(".Get = readOnlyGet", ".Get = NULL"), names)

    def test_direct_and_wrapped(self):
        result = check("""
export class Fields
    static extern "xrtCount" func count() as c_size
    static extern "write" func encode() as bytes
end
""", """
static int produce(int value) { return xrtEncode(value); }
int write(void) { return produce(42); }
""", {"xrtCount", "xrtEncode"})
        self.assertEqual(result["xrtCount"], ["Fields.count", "xrtCount"])
        self.assertEqual(result["xrtEncode"], ["Fields.encode", "write", "produce", "xrtEncode"])

    def test_callback_table_and_drop(self):
        result = check("""
extern "xrtDestroy" func _drop(Value value)
export extern "Value*" class Value
    static extern "openValue" @factory(1,0,_drop) func open() as Value
end
""", """
static void notify(void) { xrtAccept(); }
static const Source ops = {notify};
int openValue(void) { return start(&ops); }
""", {"xrtAccept", "xrtDestroy"})
        self.assertEqual(result["xrtAccept"], ["Value.open", "openValue", "ops", "notify", "xrtAccept"])
        self.assertEqual(result["xrtDestroy"], ["Value.open", "_drop", "xrtDestroy"])

    def test_private_class_requires_caller(self):
        hidden = """
extern "Pair*" class Pair
    static extern "xrtCreate" func open() as Pair
end
"""
        with self.assertRaisesRegex(ValueError, "xrtCreate"):
            check(hidden, "", {"xrtCreate"})
        call = """
export func create()
    auto pair = Pair.open()
end
"""
        self.assertEqual(check(hidden + call, "", {"xrtCreate"})["xrtCreate"],
                         ["create", "Pair.open", "xrtCreate"])

    def test_dead_function_prototype_and_text_are_not_edges(self):
        for phantom in ["void xrtGone(void);", "void dead(void) { xrtGone(); }",
                        'void adapter(void) { log("xrtGone"); }']:
            with self.subTest(phantom=phantom), self.assertRaisesRegex(ValueError, "xrtGone"):
                check('export extern "adapter" func test()', phantom, {"xrtGone"})

    def test_removing_private_call_breaks_route(self):
        bridge = """
extern "xrtCreate" func _hidden()
export func wrapper()
    // _hidden()
    println("_hidden()")
end
"""
        with self.assertRaisesRegex(ValueError, "xrtCreate"):
            check(bridge, "", {"xrtCreate"})

    def test_cyclic_adapters_do_not_hide_missing_route(self):
        with self.assertRaisesRegex(ValueError, "xrtMissing"):
            check('export extern "first" func entry()',
                  "void first() { second(); } void second() { first(); }", {"xrtMissing"})

    def test_server_paths_check_each_reviewed_entry(self):
        language = """export extern "open" func begin()
export extern "wrapped" func also()
"""
        review = {"xrtHttpServerStart": {"status": "limited", "members": ["begin", "also"]}}
        code = "void open() { xrtHttpServerStart(); } void wrapped() { open(); }"
        paths, equivalents = server_paths({"api": language}, code, review)
        self.assertFalse(equivalents)
        self.assertIn(["also", "wrapped", "open", "xrtHttpServerStart"], paths["xrtHttpServerStart"])
        with self.assertRaisesRegex(ValueError, "unreachable.*also"):
            server_paths({"api": language}, code.replace("open();", "other();"), review)

    def test_server_shortcuts_end_at_the_owned_registration(self):
        language = """export extern "adapter" func get()
export extern "useMiddleware" func use()
"""
        review = {"xrtHttpServerGet": {"status": "equivalent", "members": ["get"]},
                  "xrtHttpServerUse": {"status": "equivalent", "members": ["use"]},
                  "xrtHttpServerRouteEvents": {"status": "mapped", "members": ["get"]},
                  "xrtHttpServerUseOwned": {"status": "limited", "members": ["use"]}}
        code = "void adapter(){xrtHttpServerRouteEvents();} void useMiddleware(){xrtHttpServerUseOwned();}"
        direct, equivalents = server_paths({"api": language}, code, review)
        self.assertNotIn("xrtHttpServerGet", direct)
        self.assertEqual(equivalents["xrtHttpServerGet"], [["get", "adapter", "xrtHttpServerRouteEvents"]])
        self.assertEqual(equivalents["xrtHttpServerUse"], [["use", "useMiddleware", "xrtHttpServerUseOwned"]])
        with self.assertRaisesRegex(ValueError, "unreachable"):
            server_paths({"api": language}, code.replace("RouteEvents", "UseOwned"), review)

    def test_incomplete_native_body(self):
        with self.assertRaisesRegex(ValueError, "incomplete"):
            check('export extern "adapter" func read()', "int adapter(void) { xrtRead();", {"xrtRead"})


if __name__ == "__main__":
    unittest.main()
