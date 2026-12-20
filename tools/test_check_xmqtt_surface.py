import unittest
from collections import defaultdict

from check_xmqtt_surface import COMMIT, RESET, add_unit, handoff_source, trace


ALIAS = """bool xmqttServerCompleteSessionReset(xmqttserversessionresetticket* Ticket,
    xmqttserversessionresetresult Result)
{
    return xmqttServerCompleteSessionCommit(Ticket, Result);
}"""
SOURCES = {"api.xl": '''
export class ServerSessionRequest
    static extern "xl6Complete" func complete()
end
export class WsHandoff
    static extern "xl6TakeTcp" func attachTcp()
    static extern "xl6TakeTls" func attachTls()
end
'''}
EXPECTED = {COMMIT, RESET, "xmqttClientWsAttachTcp", "xmqttClientWsAttachTls"}


def callbacks():
    graph = defaultdict(set)
    add_unit(graph, "session.c", """
        static void complete(void) { xmqttServerCompleteSessionCommit(); }
        void xl6Complete(void) { complete(); }
    """)
    for protocol in ("Tcp", "Tls"):
        add_unit(graph, protocol + ".c", """
            static void attach(void) { xmqttClientWsAttach%s(); }
            void xl6Take%s(void) { onWorker(attach); }
        """ % (protocol, protocol))
    return graph


class MqttSurfaceTests(unittest.TestCase):
    def test_separate_local_callbacks_and_public_alias(self):
        routes = trace(SOURCES, callbacks(), EXPECTED, ALIAS)
        self.assertEqual(set(routes), EXPECTED - {RESET})
        self.assertEqual(routes["xmqttClientWsAttachTls"],
                         ["WsHandoff.attachTls", "xl6TakeTls", "Tls.c:attach", "xmqttClientWsAttachTls"])

    def test_wrong_stream_rejected_even_when_both_callbacks_exist(self):
        graph = callbacks()
        graph["xl6TakeTls"] = {"Tcp.c:attach"}
        graph["xl6TakeTcp"].add("Tls.c:attach")
        with self.assertRaisesRegex(ValueError, "attachTls"):
            trace(SOURCES, graph, EXPECTED, ALIAS)

    def test_unrelated_destructor_cannot_supply_commit(self):
        graph = callbacks()
        graph["session.c:complete"].clear()
        add_unit(graph, "journal.c", "static void complete(void) { xmqttServerCompleteSessionCommit(); }")
        with self.assertRaisesRegex(ValueError, COMMIT):
            trace(SOURCES, graph, EXPECTED, ALIAS)

    def test_reset_alias_cannot_hide_other_logic(self):
        with self.assertRaisesRegex(ValueError, "alias"):
            trace(SOURCES, callbacks(), EXPECTED, ALIAS.replace("Ticket, Result", "Ticket, 0"))

    def test_unreachable_addition(self):
        with self.assertRaisesRegex(ValueError, "xmqttNewApi"):
            trace(SOURCES, callbacks(), EXPECTED | {"xmqttNewApi"}, ALIAS)

    def test_missing_group_and_missing_host_entry(self):
        with self.assertRaisesRegex(ValueError, "group"):
            handoff_source(None, {})
        group = {"source": "native/ws_handoff.c",
                 "providedSymbols": ["xl6XmqttAttachWsTcp", "xl6XmqttAttachWsTls"],
                 "requiredSymbols": ["xl6ForeignTcpHandoffV1"]}
        with self.assertRaisesRegex(ValueError, "group"):
            handoff_source(None, {"cSourceGroups": [group]})


if __name__ == "__main__":
    unittest.main()
