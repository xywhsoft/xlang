"""Exercise XSSH ABI and language checks without an installed package."""

import ast
from copy import deepcopy
import json
from pathlib import Path
import re
import shutil
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

import check_xssh as ssh
from inventory_xrt_extlibs import inventory
import stage_xrt_source_package as staging


class WireMapping(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        temp = TemporaryDirectory()
        cls.addClassCleanup(temp.cleanup)
        cls.root = Path(temp.name)
        cls.package = cls.root / "lib/bindings/xssh"
        shutil.copytree(ssh.PACKAGE, cls.package)
        header = (cls.package / "vendor/xssh.h").read_text(encoding="utf8")
        cls.table = inventory(header.split("#if defined(XSSH_IMPLEMENTATION) && !defined(XSSH_IMPLEMENTATION_ONCE)")[0])
        cls.manifest = json.loads((cls.package / "xlang.package.json").read_bytes())

    def audit(self, manifest=None):
        with patch.object(ssh, "PACKAGE", self.package):
            return ssh.language_mapping(self.table, manifest or self.manifest)

    def reject(self, name, old, new):
        file = self.package / name
        original = file.read_bytes()
        text = original.decode("utf8").replace("\r\n", "\n")
        self.assertIn(old, text)
        try:
            file.write_text(text.replace(old, new, 1), encoding="utf8")
            with self.assertRaises(ValueError):
                self.audit()
        finally:
            file.write_bytes(original)

    def test_case_names_are_distinct(self):
        self.assertFalse(ssh.CONTRACTS.keys() & ssh.EXAMPLES.keys())

    def test_case_tables_preserve_every_declaration(self):
        # A repeated literal key disappears before a runtime set comparison.
        tree = ast.parse(Path(ssh.__file__).read_text(encoding="utf8"))
        tables = {n.targets[0].id: n.value for n in tree.body if isinstance(n, ast.Assign)
                  and isinstance(n.targets[0], ast.Name) and n.targets[0].id in {"EXAMPLES", "CONTRACTS"}}
        for key, folder in (("EXAMPLES", "examples"), ("CONTRACTS", "test")):
            names = [ast.literal_eval(k) for k in tables[key].keys]
            self.assertCountEqual(names, getattr(ssh, key).keys())
            on_disk = [f.stem for f in (self.package / folder).glob("*.xl") if f.stem != "native_binding_contract"]
            self.assertCountEqual(names, on_disk)

    def test_inventory(self):
        mapping, constants = self.audit()
        functions = self.table["functions"]
        self.assertEqual(set(mapping), set(ssh.wire(functions) | ssh.packet(functions) | ssh.codec(functions) |
                                            ssh.channel(functions) | ssh.reply_queue(functions) |
                                            ssh.channel_core(functions) | ssh.messages(functions) |
                                            ssh.channel_io(functions) | ssh.pty(functions) | ssh.requests(functions) |
                                            ssh.channels(functions) | ssh.transport_messages(functions) |
                                            ssh.kexinit(functions) | ssh.transport_state(functions) |
                                            ssh.rekey(functions) | ssh.transport_core(functions) |
                                            ssh.hostkey(functions) | ssh.known_hosts(functions) |
                                            ssh.kex_method(functions) | ssh.kex_session(functions) | ssh.kex_exchange(functions) |
                                            ssh.auth_wire(functions) | ssh.auth_session(functions) | ssh.forward_wire(functions) |
                                            ssh.connection_session(functions) | ssh.session_core(functions) | ssh.transport_tcp(functions) | ssh.session_tcp(functions) | ssh.session_reader(functions) | ssh.identity(functions) | ssh.client_core(functions) | ssh.session_stream(functions) |
                                            ssh.client(functions)))
        self.assertEqual(len(mapping), 586)
        self.assertEqual(sum(len(row["overloads"]) for row in mapping.values()), 898)
        self.assertEqual(sum(row["direct"] for row in mapping.values()), 38)
        self.assertEqual(len(constants), 451)
        self.assertEqual(constants["XSSH_NEED_MORE"], 1)

    def test_managed_client_scope(self):
        self.reject("src/client.xl", "@lifetime(\"callback\")", "@lifetime(\"owned\")")

    def test_managed_client_handler(self):
        self.reject("src/client.xl", "@c_owned_callback(5", "@c_owned_callback(6")

    def test_managed_client_view(self):
        self.reject("src/client.xl", "@c_ref(1) func ed25519", "@c_ref(0) func ed25519")

    def test_managed_client_width(self):
        self.reject("src/client.xl", "int64 ReadyTimeout", "c_uint ReadyTimeout")

    def test_managed_client_prefix(self):
        self.reject("include/xlang_xssh_client.h", "XL6SshStream link;", "void* link;")

    def test_managed_client_registration(self):
        self.reject("native/client.c", "clientHigh, clientLow", "clientLow, clientHigh")

    def test_managed_client_callback_error(self):
        self.reject("native/client.c", "self->link.failed = true", "self->link.failed = false")

    def test_managed_client_defer(self):
        self.reject("native/client.c", "return XSSH_CLIENT_HOST_DEFER", "return 0")

    def test_managed_client_length(self):
        self.reject("native/client.c", "user.Size > SIZE_MAX", "user.Size < SIZE_MAX")

    def test_managed_client_user(self):
        self.reject("native/client.c", "memcpy(storage, user.Data, user.Size)", "(void)user")

    def test_managed_client_version(self):
        self.reject("native/client.c", "memcpy(storage + user.Size, version.Data, version.Size)", "(void)version")

    def test_managed_client_dispatch(self):
        self.reject("native/client.c", "link->dispatchData = xrtSshClientNetData(&self->value)", "link->dispatchData = NULL")

    def test_managed_client_drop(self):
        self.reject("native/client.c", "xl6SshStreamDrop(link)", "(void)link")

    def test_managed_client_release(self):
        self.reject("native/client.c", "self->link.session = NULL", "(void)self")

    def test_managed_client_current(self):
        self.reject("native/client.c", "xrtSshClientIsCurrent(&self->value)", "true")

    def test_managed_client_limit(self):
        self.reject("native/client.c", "capacity > event->client->value.Config.GlobalReplyLimit", "false")

    def test_managed_client_pin(self):
        self.reject("native/client.c", "view.Size > capacity", "false")

    def test_managed_client_reject(self):
        self.reject("native/client.c", "xrtSshClientHostKeyReject", "xrtSshClientHostKeyAccept")

    def test_managed_client_nested(self):
        self.reject("native/client.c", "code != XSSH_ERROR_SPACE", "false")

    def test_managed_client_auth_guard(self):
        self.reject("native/client.c", "!self->value.AuthNotified && !self->retryAuth", "false")

    def test_managed_client_reset_auth(self):
        self.reject("native/client.c", "core->Config.AuthenticateData = NULL", "(void)core")

    def test_managed_client_wipe(self):
        self.reject("native/client.c", "xrtSecureZero(core->Output, core->OutputCapacity)", "(void)core")

    def test_managed_client_identity(self):
        self.reject("native/client.c", "xl6SshIdentityFields(input, length, view, &identity)", "true")

    def test_managed_client_methods(self):
        self.reject("native/client.c", "methods.Size > capacity", "false")

    def test_managed_client_packet(self):
        self.reject("native/client.c", "*size > capacity", "false")

    def test_managed_client_decision(self):
        self.reject("native/client.c", "decision > XSSH_SESSION_STREAM_ABORT", "false")

    def test_managed_client_retry(self):
        self.reject("native/client.c", "xrtSshClientPacketRetry", "xrtSshClientPacketReject")

    def test_managed_client_abort(self):
        self.reject("native/client.c", "event->kind == CLIENT_CLOSE) return false", "false) return false")

    def test_client_channel_writer_scope(self):
        self.reject("src/client.xl", "class ClientWriter @header(\"xlang_xssh_client.h\") @lifetime(\"callback\")", "class ClientWriter @header(\"xlang_xssh_client.h\") @lifetime(\"owned\")")

    def test_client_channel_writer_binding(self):
        self.reject("src/client.xl", "@c_sync_callback(1,-1", "@c_sync_callback(0,-1")

    def test_client_channel_channel_size(self):
        self.reject("src/client.xl", "int64 local=-1", "c_uint local=0")

    def test_client_channel_builder(self):
        self.reject("src/client.xl", "@c_outputs(-1,3) func openChannel", "@c_outputs(-1,2) func openChannel")

    def test_client_channel_notice_id(self):
        self.reject("native/client.c", "notice->Channel ? notice->Channel->Core.Local : 0", "0")

    def test_client_channel_notification(self):
        self.reject("native/client.c", "notice->HasReplyToken", "true")

    def test_client_channel_ready(self):
        self.reject("native/client.c", "!event->client->building &&", "true &&")

    def test_client_channel_owner(self):
        self.reject("native/client.c", "xrtSshClientOwnsChannel(client, channel)", "true")

    def test_client_channel_channel_get(self):
        self.reject("native/client.c", "xrtSshChannelsGet(channels, local)", "NULL")

    def test_client_channel_callback(self):
        self.reject("native/client.c", "builder->client->building = true", "builder->client->building = false")

    def test_client_channel_callback_err(self):
        self.reject("native/client.c", "wrapper.code != XSSH_OK", "false")

    def test_client_channel_callback_ret(self):
        self.reject("native/client.c", "return ok ? XSSH_OK : XSSH_ERROR_CALLBACK", "return XSSH_OK")

    def test_client_channel_budget(self):
        self.reject("native/client.c", "limit > sizeof(scratch)", "false")

    def test_client_channel_wipe(self):
        self.reject("native/client.c", "xrtSecureZero(scratch, limit)", "(void)limit")

    def test_client_channel_snapshot(self):
        self.reject("native/client.c", "measureClient(&snapshot", "measureClient(channel")

    def test_client_channel_truncation(self):
        self.reject("native/client.c", "local > UINT32_MAX", "false")

    def test_client_channel_missing_id(self):
        self.reject("native/client.c", "local >= 0 && !channel", "false")

    def test_client_channel_global_queue(self):
        self.reject("native/client.c", "channelReply ? &channel->Replies : NULL", "&channel->Replies")

    def test_client_channel_payload(self):
        self.reject("native/client.c", "client->Stream.Session.Session.WritePayload = (xbytesview){0}", "(void)client")

    def test_client_channel_open(self):
        self.reject("native/client.c", "xrtSshClientChannelOpen(&event->client->value", "xrtSshClientChannelAccept(&event->client->value")

    def test_client_channel_kind(self):
        self.reject("native/client.c", "XSSH_CONNECTION_PACKET_CHANNEL_OPEN", "0")

    def test_client_channel_reject(self):
        self.reject("native/client.c", "xrtSshClientChannelReject", "xrtSshClientChannelAccept")

    def test_client_channel_window(self):
        self.reject("native/client.c", "channel->Window.ReceiveWindow, channel->Window.ReceiveMaxPacket", "0, 0")

    def test_client_channel_first_error(self):
        self.reject("native/client.c", "target->code = xrtSshWriteByte(", "xrtSshWriteByte(")

    def test_client_channel_data_read(self):
        self.reject("native/client.c", "xrtSshChannelIoRead(&channel->Io, stream, output, capacity, read)", "XSSH_OK")

    def test_client_channel_data_write(self):
        self.reject("native/client.c", "xrtSshChannelIoWrite(&channel->Io, stream, payload.Data, payload.Size)", "XSSH_OK")

    def test_client_service_macro(self):
        self.reject("src/client.xl", "XSSH_CHANNEL_TYPE_SESSION = \"session\"", "XSSH_CHANNEL_TYPE_SESSION = \"other\"")

    def test_client_service_token(self):
        self.reject("src/client.xl", "bool wantReply=false, uint64 token=0", "bool wantReply=false, c_uint token=0")

    def test_client_service_window(self):
        self.reject("src/client.xl", "c_uint columns, c_uint rows", "c_ushort columns, c_uint rows")

    def test_client_service_fields(self):
        self.reject("src/client.xl", "@c_outputs(-1,1,2) func acceptForwarded", "@c_outputs(-1,2,1) func acceptForwarded")

    def test_client_service_modes(self):
        self.reject("src/client.xl", "@c_bytes_view(6) func terminal", "@c_bytes_view(5) func terminal")

    def test_client_service_session_open(self):
        self.reject("native/client.c", "xrtSshClientSessionOpen(&event->client->value, &channel)", "XSSH_ERROR_CALLBACK")

    def test_client_service_session_env(self):
        self.reject("native/client.c", "xrtSshClientSessionEnv(&event->client->value, channel", "xrtSshClientSessionEnv(&event->client->value, NULL")

    def test_client_service_session_pty(self):
        self.reject("native/client.c", "xrtSshClientSessionPty(&event->client->value, channel", "xrtSshClientSessionPty(&event->client->value, NULL")

    def test_client_service_session_resize(self):
        self.reject("native/client.c", "xrtSshClientSessionResize(&event->client->value, channel", "xrtSshClientSessionResize(&event->client->value, NULL")

    def test_client_service_direct(self):
        self.reject("native/client.c", "originPort > UINT16_MAX", "false")

    def test_client_service_current(self):
        self.reject("native/client.c", "xrtSshClientForwardedTcpipAccept(client, incoming, &fields", "xrtSshClientForwardedTcpipAccept(client, NULL, &fields")

    def test_client_service_packet(self):
        self.reject("native/client.c", "const void* base = packet->Session.Payload.Data", "const void* base = NULL")

    def test_client_service_host(self):
        self.reject("native/client.c", "xl6SshMessageRange(base, fields.Host.Data, fields.Host.Size)", "(XL6SshRange){0}")

    def test_client_service_source(self):
        self.reject("native/client.c", "xl6SshMessageRange(base, fields.Originator.Data, fields.Originator.Size)", "(XL6SshRange){0}")

    def test_client_service_origin(self):
        self.reject("native/client.c", "result->OriginatorPort = fields.OriginatorPort", "result->OriginatorPort = fields.Port")

    def test_client_service_dest(self):
        self.reject("native/client.c", "result->Port = fields.Port", "result->Port = fields.OriginatorPort")

    def test_client_service_cancel(self):
        self.reject("native/client.c", "xrtSshClientTcpipForwardCancel(&event->client->value, address, port, token)", "xrtSshClientTcpipForward(&event->client->value, address, port, token)")

    def test_client_service_request(self):
        self.reject("native/client.c", "xrtSshClientTcpipForward(&event->client->value, address, port, token)", "xrtSshClientTcpipForward(&event->client->value, address, port, 0)")

    def test_client_wait_token(self):
        self.reject("src/client.xl", "func channelReplyAsync(c_uint local, uint64 token)", "func channelReplyAsync(c_uint local, c_uint token)")

    def test_client_wait_result(self):
        self.reject("src/client.xl", "func takeFuture(uint64 ticket) as ClientFuture", "func takeFuture(uint64 ticket) as Client")

    def test_client_wait_read(self):
        self.reject("src/client.xl", "func channelReadAsync(c_uint local, c_uint stream=0)", "func channelReadAsync(c_uint local, c_uint stream=1)")

    def test_client_wait_policy(self):
        self.reject("native/client.c", ".RequestClose = requestFutureClose", ".RequestClose = NULL")

    def test_client_wait_trace(self):
        self.reject("native/client.c", ".TraceRaw = traceClientFuture", ".TraceRaw = NULL")

    def test_client_wait_cancel(self):
        self.reject("native/client.c", "(void)xrtFutureCancel(future);", "xrtFutureState(future);")

    def test_client_wait_future_release(self):
        self.reject("native/client.c", "xrtFutureDestroy(future)", "xrtFutureState(future)")

    def test_client_wait_owner(self):
        self.reject("native/client.c", "visit(xrtFutureOwnership(raw), context)", "true")

    def test_client_wait_slot_owner(self):
        self.reject("native/client.c", "visit(xrtFutureOwnership(block->slots[i].future), context)", "true")

    def test_client_wait_release_extra(self):
        self.reject("native/client.c", "block != &self->waits", "false")

    def test_client_wait_extra(self):
        self.reject("native/client.c", "xrtCalloc(1, sizeof(*extra))", "NULL")

    def test_client_wait_id(self):
        self.reject("native/client.c", "xrtAtomic64FetchAdd(&nextWaitId, 1, XMEMORY_RELAXED)", "0")

    def test_client_wait_publish(self):
        self.reject("native/client.c", "slot->future = future", "slot->future = NULL")

    def test_client_wait_move(self):
        self.reject("native/client.c", "*slot = (XL6SshWaitSlot){0}", "slot->id = id")

    def test_client_wait_take(self):
        self.reject("native/client.c", "if (xrtNetEngineCurrent(self->link.engine))", "if (false)")

    def test_client_wait_drop(self):
        self.reject("native/client.c", "claimWait(event->client, id)", "NULL")

    def test_client_wait_current(self):
        self.reject("native/client.c", "!event->client->building && xrtSshClientIsCurrent(&event->client->value)", "true")

    def test_client_wait_wait(self):
        self.reject("native/client.c", "publishWait(event->client, xrtSshClientWaitAsync", "publishWait(NULL, xrtSshClientWaitAsync")

    def test_client_wait_channel(self):
        self.reject("native/client.c", "publishWait(event->client, xrtSshClientChannelWaitAsync", "publishWait(NULL, xrtSshClientChannelWaitAsync")

    def test_client_wait_reply(self):
        self.reject("native/client.c", "publishWait(event->client, xrtSshClientChannelReplyAsync", "publishWait(NULL, xrtSshClientChannelReplyAsync")

    def test_client_wait_global(self):
        self.reject("native/client.c", "publishWait(event->client, xrtSshClientGlobalReplyAsync", "publishWait(NULL, xrtSshClientGlobalReplyAsync")

    def test_client_wait_bytes(self):
        self.reject("native/client.c", "publishWait(event->client, xrtSshClientChannelReadAsync", "publishWait(NULL, xrtSshClientChannelReadAsync")

    def test_client_wait_credit(self):
        self.reject("native/stream.c", "xl6SshClientDropWaits((XL6SshClient*)self)", "(void)self")

    def test_client_wait_walk(self):
        self.reject("native/stream.c", "!xl6SshClientTraceWaits((const XL6SshClient*)self, visit, context)", "false")

    def test_client_listener_listen_handler(self):
        self.reject("src/client.xl", "@factory(10,0,_dropClient) func listenOnce", "@factory(9,0,_dropClient) func listenOnce")

    def test_client_listener_port(self):
        self.reject("src/client.xl", "get localPort() as c_ushort", "get localPort() as c_uint")

    def test_client_listener_branch(self):
        self.reject("native/client.c", "(!listen && !port)", "(!listen || !port)")

    def test_client_listener_submit(self):
        self.reject("native/client.c", "xl6SshStreamSubmit(link, engine, target, listen)", "xl6SshStreamSubmit(link, engine, target, false)")

    def test_client_listener_connect(self):
        self.reject("native/client.c", "startClient(false, NULL, NULL, NULL, engine", "startClient(true, NULL, NULL, NULL, engine")

    def test_client_listener_listen(self):
        self.reject("native/client.c", "startClient(true, NULL, NULL, NULL, engine", "startClient(false, NULL, NULL, NULL, engine")

    def test_client_listener_local(self):
        self.reject("native/client.c", "xl6SshStreamPort(&self->link)", "0")

    def test_client_listener_attach(self):
        self.reject("native/client.c", "xrtSshClientAttach(&self->value, peer)", "true")

    def test_client_listener_client(self):
        self.reject("native/stream.c", "self->client ? xl6SshClientAttach((XL6SshClient*)self, peer)", "false ? true")

    def test_client_listener_reject(self):
        self.reject("native/stream.c", "if (!attached ||", "if (false ||")

    def test_client_listener_close(self):
        self.reject("native/stream.c", "netClose(peer, XNET_RESULT_CANCELLED, NULL, self)", "(void)peer")

    def test_client_dial_callback(self):
        self.reject("src/client.xl", "@factory(11,0,_dropClient) func dial", "@factory(10,0,_dropClient) func dial")

    def test_client_dial_cancel_callback(self):
        self.reject("src/client.xl", "@factory(12,0,_dropClient) func dial", "@factory(11,0,_dropClient) func dial")

    def test_client_dial_token(self):
        self.reject("native/client.c", "xl6CancellationTokenHandlePolicyV1Get()", "NULL")

    def test_client_dial_pre_cancel(self):
        self.reject("native/client.c", "xrtCancelRequested(access.raw)", "false")

    def test_client_dial_watch(self):
        self.reject("native/client.c", "xrtCancelWatch(cancel, cancelDial, call.operation)", "NULL")

    def test_client_dial_unwatch(self):
        self.reject("native/client.c", "xrtCancelUnwatchChecked(watch)", "true")

    def test_client_dial_resolver(self):
        self.reject("native/client.c", "xl6NetResolverHandlePolicyV1Get()", "NULL")

    def test_client_dial_resolver_scope(self):
        self.reject("native/client.c", "xl6ExecutionResourceLeaveV1(&scope)", "(void)scope")

    def test_client_dial_worker(self):
        self.reject("native/client.c", "xrtNetEngineCurrent(engine)", "false")

    def test_client_dial_pin(self):
        self.reject("native/client.c", "xrtNetEnginePin(engine)", "true")

    def test_client_dial_submit(self):
        self.reject("native/client.c", "xrtSshClientDial(&call->self->value", "xrtSshClientDial(NULL")

    def test_client_dial_name(self):
        self.reject("native/client.c", "memchr(host.Data, 0, host.Size)", "false")

    def test_client_dial_publish(self):
        self.reject("native/client.c", "xrtAtomic32Store(&call->completed, 1, XMEMORY_RELEASE)", "(void)call")

    def test_client_dial_join(self):
        self.reject("native/client.c", "xrtAtomic32Load(&call.completed, XMEMORY_ACQUIRE)", "true")

    def test_client_dial_owner(self):
        self.reject("native/client.c", "xl6SshStreamAdoptDial(&call->self->link, peer)", "true")

    def test_client_dial_adopt(self):
        self.reject("native/stream.c", "if (xrtNetStreamSetEventsOwnedV1(peer, self, &streamPolicy)) return true;", "if (true) return true;")

    def test_client_dial_retire(self):
        self.reject("native/client.c", "xrtNetStreamWaitRetired(call.peer, XRT_WAIT_FOREVER)", "XWAIT_OK")

    def test_client_dial_abort(self):
        self.reject("native/client.c", "xrtNetStreamAbort(call.peer)", "true")

    def test_client_dial_result(self):
        self.reject("native/client.c", "if (ok && call.managed) return true", "if (ok) return true")

    def test_client_dial_release(self):
        self.reject("native/client.c", "xrtNetDialDestroy(call.operation)", "(void)0")

    def test_io_stream_width(self):
        self.reject("src/channel_io.xl", "readable(c_uint stream)", "readable(c_uchar stream)")

    def test_io_size(self):
        self.reject("src/channel_io.xl", "c_size SendLimit", "c_uint SendLimit")

    def test_io_constant(self):
        self.reject("src/channel_io.xl", "XSSH_CHANNEL_IO_STDERR = 1", "XSSH_CHANNEL_IO_STDERR = 2")

    def test_io_expired_input(self):
        self.reject("src/channel_io.xl", "@lifetime(\"callback\")", "@lifetime(\"owned\")")

    def test_io_pool_retention(self):
        self.reject("native/channel_io.c", "xrtRefRetain(&pool->refs)", "0")

    def test_io_borrow_gap(self):
        self.reject("native/channel_io.c", "end - list->tracked", "end")

    def test_io_ref_release(self):
        self.reject("native/channel_io.c", "releaseBlock, block);", "NULL, block);")

    def test_io_take_exclusive(self):
        self.reject("native/channel_io.c", "if (count != 2)", "if (count < 2)")

    def test_io_receive_range(self):
        self.reject("native/channel_io.c", "length, range, &payload", "length, NULL, &payload")

    def test_io_send_rollback(self):
        self.reject("native/channel_io.c", "else restoreBefore(state);", "")

    def test_io_dispatch(self):
        self.reject("native/channel_io.c", "xrtSshChannelIoReceiveAbort", "xrtSshChannelIoSendAbort")

    def test_io_busy(self):
        self.reject("native/channel_io.c", ".Busy = busyIo", ".Busy = NULL")

    def test_io_commit(self):
        self.reject("native/channel_io.c", "&state->io.ChannelAfter", "&state->io.ChannelBefore")

    def test_io_open(self):
        self.reject("include/xlang_xssh_channel_io.h", "xl6SshIoOpen(channel, config, NULL, out)", "xl6SshIoOpen(channel, NULL, NULL, out)")

    def test_pty_cursor(self):
        self.reject("src/pty.xl", "c_size Index", "c_uint Index")

    def test_pty_opcode(self):
        self.reject("src/pty.xl", "c_uchar Opcode", "c_uint Opcode")

    def test_pty_constant(self):
        self.reject("src/pty.xl", "XSSH_TTY_OP_ECHO = 53", "XSSH_TTY_OP_ECHO = 52")

    def test_pty_tag(self):
        self.reject("src/pty.xl", "\"pty-req\"", "\"pty\"")

    def test_pty_field(self):
        self.reject("src/pty.xl", "c_uint Rows", "c_uchar Rows")

    def test_pty_writer(self):
        self.reject("include/xlang_xssh_pty.h", "terminal, columns, rows, pixelWidth", "terminal, rows, columns, pixelWidth")

    def test_pty_bounds(self):
        self.reject("include/xlang_xssh_pty.h", "cursor->Count > payload.Size / 5", "cursor->Count > payload.Size")

    def test_pty_index(self):
        self.reject("include/xlang_xssh_pty.h", "cursor->Index * 5", "cursor->Index * 4")

    def test_pty_offset(self):
        self.reject("include/xlang_xssh_pty.h", "xl6SshMessageRange(input, pty.Modes", "xl6SshMessageRange(payload.Data, pty.Modes")

    def test_pty_stride(self):
        self.reject("include/xlang_xssh_pty.h", "next->Index = modes.Index;", "next->Index = 0;")

    def test_io_borrow_release(self):
        self.reject("native/channel_io.c", "entry == &list->local", "entry != &list->local")

    def test_request_length(self):
        self.reject("src/requests.xl", "c_uint LengthMs", "c_uchar LengthMs")

    def test_request_env(self):
        self.reject("src/requests.xl", "WireRange Value", "c_size Value")

    def test_request_constant(self):
        self.reject("src/requests.xl", "\"xon-xoff\"", "\"xon\"")

    def test_request_direct(self):
        self.reject("src/requests.xl", "xrtSshChannelSignalValid", "xrtSshNameValid")

    def test_request_range(self):
        self.reject("src/requests.xl", "readExec(Buffer input, WireRange range)", "readExec(Buffer input)")

    def test_request_shape(self):
        self.reject("include/xlang_xssh_requests.h", "columns, rows, pixelWidth, pixelHeight);", "rows, columns, pixelWidth, pixelHeight);")

    def test_request_message(self):
        self.reject("include/xlang_xssh_requests.h", "xl6SshMessageRange(input, value.Message.Data", "xl6SshMessageRange(payload.Data, value.Message.Data")

    def test_request_envelope(self):
        self.reject("include/xlang_xssh_requests.h", "xrtSshChannelRequestRead(payload, &request)", "XSSH_OK")

    def test_request_args(self):
        self.reject("include/xlang_xssh_requests.h", "recipient, wantReply, name, value);", "recipient, wantReply, value, name);")

    def test_request_status(self):
        self.reject("include/xlang_xssh_requests.h", "xrtSshChannelExitStatusRead(&request, &value)", "xrtSshChannelBreakRead(&request, &value)")

    def test_exchange_readonly(self):
        self.reject("src/kex_exchange.xl", "class KexSessionView", "class Other")

    def test_exchange_scope(self):
        self.reject("src/kex_exchange.xl", "@lifetime(\"callback\")", "@lifetime(\"owned\")")

    def test_exchange_pool(self):
        self.reject("src/kex_exchange.xl", "@factory(2,0,_dropKexExchange)", "@factory(1,0,_dropKexExchange)")

    def test_exchange_prepare(self):
        self.reject("src/kex_exchange.xl", "@c_ref(3)", "@c_ref(2)")

    def test_exchange_record(self):
        self.reject("src/kex_exchange.xl", "@c_outputs(-1,4,5)", "@c_outputs(-1,5,4)")

    def test_exchange_readonly_mutation(self):
        self.reject("src/kex_exchange.xl", "func inspectSession(func(KexSessionView)", "func inspectSession(func(KexSessionRef)")

    def test_exchange_expiry(self):
        self.reject("src/kex_exchange.xl", "@scope(\"XL6SshExchangeScope\")", "")

    def test_exchange_session_retention(self):
        self.reject("native/kex_exchange.c", "self->access.view = NULL", "self->access.view = state")

    def test_exchange_owner(self):
        self.reject("native/kex_exchange.c", "xl6SshPoolAcquire(pool)", "NULL")

    def test_exchange_role(self):
        self.reject("native/kex_exchange.c", "native, (xsshrole)role", "native, XSSH_ROLE_SERVER")

    def test_exchange_release(self):
        self.reject("native/kex_exchange.c", "xl6SshPoolDrop(self->pool);", "")

    def test_exchange_rollback(self):
        self.reject("native/kex_exchange.c", "xl6SshPoolDrop(pool);", "")

    def test_exchange_clear(self):
        self.reject("native/kex_exchange.c", "xrtSshKexExchangeClear(&self->value);", "")

    def test_exchange_busy(self):
        self.reject("native/kex_exchange.c", "if (exchange->active)", "if (false)")

    def test_exchange_staging(self):
        self.reject("native/kex_exchange.c", "host.Size > sizeof(self->host[next])", "false")

    def test_exchange_promotion(self):
        self.reject("native/kex_exchange.c", "if (status == XSSH_OK) self->slot = next;", "self->slot = next;")

    def test_exchange_storage(self):
        self.reject("native/kex_exchange.c", "host.Data = self->host[next];", "")

    def test_exchange_bounds(self):
        self.reject("native/kex_exchange.c", "size != XSSH_CURVE25519_PRIVATE_SIZE", "false")

    def test_exchange_transcript(self):
        self.reject("native/kex_exchange.c", "record.ClientVersion, record.ServerVersion", "record.ServerVersion, record.ClientVersion")

    def test_exchange_version(self):
        self.reject("native/kex_exchange.c", "xrtSshKexExchangeVersionCommit", "xrtSshKexExchangeVersionAbort")

    def test_exchange_direction(self):
        self.reject("native/kex_exchange.c", "direction, payload", "XSSH_TRANSPORT_LOCAL, payload")

    def test_exchange_ref(self):
        self.reject("native/kex_exchange.c", "self->access.writable = state;", "self->access.writable = NULL;")

    def test_exchange_const(self):
        self.reject("native/kex_exchange.c", "XL6SshKexView view = {.view = state};", "XL6SshKexView view = {0};")

    def test_exchange_range(self):
        self.reject("include/xlang_xssh_kex_exchange.h", "direction, input, size, NULL", "direction, input, 0, NULL")

    def test_session_listener_local(self):
        self.reject("src/stream.xl", "get localPort() as c_ushort", "get localPort() as c_int")

    def test_session_listener_listen(self):
        self.reject("src/stream.xl", "func listenOnce(NetEngine", "func listenOnce(TcpListener")

    def test_session_listener_claim(self):
        self.reject("native/stream.c", "xrtAtomic32CompareExchange(&self->claimed, &expected, 1", "xrtAtomic32CompareExchange(&self->claimed, &expected, 0")

    def test_session_listener_accept_close(self):
        self.reject("native/stream.c", "(void)xrtNetListenerClose(listener);", "(void)listener;")

    def test_session_listener_limit(self):
        self.reject("native/stream.c", "config.AcceptConcurrency = 1;", "config.AcceptConcurrency = 3;")

    def test_session_listener_serve(self):
        self.reject("native/stream.c", "listen && config->Role != XSSH_ROLE_SERVER", "false")

    def test_session_listener_owner_admit(self):
        self.reject("native/stream.c", "!attached || !xrtNetStreamSetEventsOwnedV1(peer, self, &streamPolicy)", "!attached || false")

    def test_session_listener_inbound(self):
        self.reject("native/stream.c", "xrtSshSessionStreamAttach(self->session, peer)", "true")

    def test_session_listener_acquired(self):
        self.reject("native/stream.c", "xrtAtomicPtrStore(&self->accepted, peer, XMEMORY_SEQ_CST)", "(void)peer")

    def test_session_listener_fallback(self):
        self.reject("native/stream.c", "XNET_RESULT_CANCELLED, NULL, self", "XNET_RESULT_OK, NULL, self")

    def test_session_listener_unbound(self):
        self.reject("native/stream.c", "if (self->session->Stream == peer)", "if (false)")

    def test_session_listener_assigned(self):
        self.reject("native/stream.c", "self->affinity = xrtNetWorkerIndex(xrtNetStreamWorker(peer))", "self->affinity = 0")

    def test_session_listener_armed(self):
        self.reject("native/stream.c", "xrtAtomic32Store(&self->claimed, 2, XMEMORY_RELEASE)", "xrtAtomic32Store(&self->claimed, 1, XMEMORY_RELEASE)")

    def test_session_listener_cross_stop(self):
        self.reject("native/stream.c", "xrtAtomic32Store(&self->stopped, 1, XMEMORY_SEQ_CST)", "(void)self")

    def test_session_listener_accepted_ref(self):
        self.reject("native/stream.c", "xrtNetStreamDestroy(accepted)", "(void)accepted")

    def test_session_listener_listener_ref(self):
        self.reject("native/stream.c", "xrtNetListenerDestroy(self->listener)", "(void)self")

    def test_session_listener_adopted(self):
        self.reject("native/stream.c", "xrtNetStreamOwnership(accepted)", "xrtNetStreamOwnership(NULL)")

    def test_session_listener_listening(self):
        self.reject("native/stream.c", "xrtNetListenerOwnership(self->listener)", "xrtNetListenerOwnership(NULL)")

    def test_session_listener_terminal(self):
        self.reject("native/stream.c", "if (!xrtAtomic32Load(&self->claimed, XMEMORY_ACQUIRE)) netDropped(self);", "netDropped(self);")

    def test_session_listener_port_read(self):
        self.reject("native/stream.c", "xrtNetListenerLocal(self->listener, &address)", "true")

    def test_session_listener_unpin(self):
        self.reject("native/stream.c", "xrtNetListenOwnedV1(engine, &config, self, &listenerPolicy)", "NULL")

    def test_session_stream_scope(self):
        self.reject("src/stream.xl", "@lifetime(\"callback\")", "@lifetime(\"owned\")")

    def test_session_stream_owner(self):
        self.reject("src/stream.xl", "@c_owned_callback(4,-1,\"XL6SshStreamOwner\",0)", "")

    def test_session_stream_drop(self):
        self.reject("src/stream.xl", "@factory(8,0,_dropSessionStream)", "@factory(8,0,_dropSessionTcp)")

    def test_session_stream_wake_tag(self):
        self.reject("src/stream.xl", "STREAM_WAKE = 12", "STREAM_WAKE = 1")

    def test_session_stream_port(self):
        self.reject("src/stream.xl", "c_ushort port", "c_uint port")

    def test_session_stream_copy(self):
        self.reject("src/stream.xl", "packet(Buffer output)", "packet(bytes output)")

    def test_session_stream_policy(self):
        self.reject("src/stream.xl", "@policy(\"xl6SshStreamPolicy\")", "")

    def test_session_stream_trace(self):
        self.reject("native/stream.c", "xrtNetEngineOwnership(self->engine)", "xrtNetEngineOwnership(NULL)")

    def test_session_stream_trace_closure(self):
        self.reject("native/stream.c", "visit(self->owner.reference, context)", "true")

    def test_session_stream_retain(self):
        self.reject("native/stream.c", "owner->Hold(owner->reference.Data)", "true")

    def test_session_stream_last(self):
        self.reject("native/stream.c", "xrtOwnershipRefRelease(&self->refs) != 0", "false")

    def test_session_stream_drop_owner(self):
        self.reject("native/stream.c", "self->owner.Drop(self->owner.reference.Data)", "true")

    def test_session_stream_abort(self):
        self.reject("native/stream.c", "self->failed = true;", "self->failed = false;")

    def test_session_stream_failure(self):
        self.reject("native/stream.c", "xl6CallbackFailureRecordV1(result)", "(void)result")

    def test_session_stream_network(self):
        self.reject("native/stream.c", "self->refs = 2;", "self->refs = 1;")

    def test_session_stream_affinity(self):
        self.reject("native/stream.c", "xrtNetEnginePostOwnedV1(self->engine, self->affinity", "xrtNetEnginePostOwnedV1(self->engine, 0")

    def test_session_stream_gate(self):
        self.reject("native/stream.c", "!xl6SshStreamFinished(self)", "true")

    def test_session_stream_event(self):
        self.reject("native/stream.c", "xrtEventSet(&self->done)", "false")

    def test_session_stream_engine(self):
        self.reject("native/stream.c", "xrtNetEnginePin(engine)", "true")

    def test_session_stream_release(self):
        self.reject("native/stream.c", "xrtNetEngineUnpin(self->engine)", "true")

    def test_session_stream_worker(self):
        self.reject("native/stream.c", "xrtNetEngineCurrent(self->engine)", "false")

    def test_session_stream_lease(self):
        self.reject("native/stream.c", "xrtOwnershipRefRetain(&self->refs)", "1")

    def test_session_stream_dispatch(self):
        self.reject("native/stream.c", "self->dispatch->Drain", "self->dispatch->End")

    def test_session_stream_reject(self):
        self.reject("native/stream.c", "xrtSshSessionStreamReject(event->stream->session)", "xrtSshSessionStreamAccept(event->stream->session)")

    def test_session_stream_payload(self):
        self.reject("native/stream.c", "session->Session.WritePayload = (xbytesview){0};", "(void)session;")

    def test_session_stream_capacity(self):
        self.reject("native/stream.c", "if (*size > capacity) return XSSH_ERROR_SPACE;", "if (false) return XSSH_ERROR_SPACE;")

    def test_session_stream_version(self):
        self.reject("native/stream.c", "version.Size > capacity", "version.Size >= capacity")

    def test_session_stream_hold(self):
        self.reject("native/stream.c", "packet, XSSH_SESSION_STREAM_HOLD, false", "packet, XSSH_SESSION_STREAM_ACCEPT, false")

    def test_session_stream_nested(self):
        self.reject("native/stream.c", "!event->visiting &&", "true &&")

    def test_session_stream_prohibit(self):
        self.reject("native/stream.c", "event->kind == STREAM_VERSION || event->kind == STREAM_CLOSE", "false")

    def test_session_stream_host(self):
        self.reject("native/stream.c", "host.Size > capacity", "false")

    def test_session_stream_stable(self):
        self.reject("native/stream.c", "memcpy(bridge->host[next], host.Data, host.Size)", "(void)host")

    def test_session_stream_inspect(self):
        self.reject("native/stream.c", "xl6SshSessionCoreKexConst(bridge,", "xl6SshSessionCoreKex(bridge,")

    def test_session_stream_decision(self):
        self.reject("native/stream.c", "decision > XSSH_SESSION_STREAM_ABORT", "false")

    def test_client_core_password(self):
        self.reject("src/session_tcp.xl", "clientPassword(Buffer password", "clientPassword(string password")

    def test_client_core_key(self):
        self.reject("src/session_tcp.xl", "clientEd25519(Buffer input", "clientEd25519(bytes input")

    def test_client_core_output(self):
        self.reject("src/session_tcp.xl", "c_size OutputLimit", "c_uint OutputLimit")

    def test_client_core_version(self):
        self.reject("src/session_tcp.xl", "XSSH_CLIENT_VERSION_DEFAULT = \"SSH-2.0-xssh\"", "XSSH_CLIENT_VERSION_DEFAULT = \"\"")

    def test_client_core_methods(self):
        self.reject("src/session_tcp.xl", "func clientMethods(Buffer output) as (c_int, c_size, bool)", "func clientMethods(Buffer output) as (c_int, c_size)")

    def test_client_core_config(self):
        self.reject("native/session_tcp.c", "config->ProbeNone = value.ProbeNone", "config->ProbeNone = true")

    def test_client_core_defer(self):
        self.reject("native/session_tcp.c", "return XSSH_CLIENT_HOST_DEFER;", "return XSSH_CLIENT_HOST_ACCEPT;")

    def test_client_core_role(self):
        self.reject("native/session_tcp.c", "self->value.Session.Role != XSSH_ROLE_CLIENT", "false")

    def test_client_core_storage(self):
        self.reject("native/session_tcp.c", "user.Size > SIZE_MAX - sizeof(XL6SshClientCore) - version.Size", "false")

    def test_client_core_version_copy(self):
        self.reject("native/session_tcp.c", "memcpy(storage, version.Data, version.Size)", "(void)storage")

    def test_client_core_username(self):
        self.reject("native/session_tcp.c", "settings.User = (xstrview){storage + version.Size, user.Size}", "settings.User = user")

    def test_client_core_held(self):
        self.reject("native/session_tcp.c", "settings.HostKey = deferClientHost;", "settings.HostKey = NULL;")

    def test_client_core_reader(self):
        self.reject("native/session_tcp.c", "!self->reading && !xl6SshSessionReaderInit(self)", "false")

    def test_client_core_destructor(self):
        self.reject("native/session_tcp.c", "xrtSshClientCoreClear(&self->client->core);", "(void)self;")

    def test_client_core_clear(self):
        self.reject("native/session_tcp.c", "if (self->client) return false;", "(void)self;")

    def test_client_core_observe(self):
        self.reject("native/session_tcp.c", "xrtSshClientCoreObserve(&client->core, &self->value, &packet)", "0")

    def test_client_core_snapshot(self):
        self.reject("native/session_tcp.c", "self->client->observed = false;", "self->client->observed = true;")

    def test_client_core_offset(self):
        self.reject("native/session_tcp.c", "xl6SshMessageRange(base, failure.Methods.Data, failure.Methods.Size)", "(XL6SshRange){0}")

    def test_client_core_bounds(self):
        self.reject("native/session_tcp.c", "&client->failure.Methods, &methods", "NULL, &methods")

    def test_client_core_partial(self):
        self.reject("native/session_tcp.c", "session->Auth.Failure.PartialSuccess = client->failure.PartialSuccess", "session->Auth.Failure.PartialSuccess = true")

    def test_client_core_reset(self):
        self.reject("native/session_tcp.c", "session->Auth.Failure = (xsshauthfailure){0};", "(void)session;")

    def test_client_core_observe_once(self):
        self.reject("native/session_tcp.c", "if (client->observed) return XSSH_OK;", "(void)client;")

    def test_client_core_commit(self):
        self.reject("native/session_tcp.c", "int status = xl6SshClientCoreObserve(self);", "int status = 0;")

    def test_client_core_capacity(self):
        self.reject("native/session_tcp.c", "methods.Size > capacity", "false")

    def test_client_core_copy(self):
        self.reject("native/session_tcp.c", "memcpy(output, methods.Data, methods.Size)", "(void)output")

    def test_client_core_gate(self):
        self.reject("native/session_tcp.c", "!client->awaiting ||", "")

    def test_client_core_auth(self):
        self.reject("native/session_tcp.c", "core->Config.Authenticate = NULL;", "(void)core;")

    def test_client_core_secret(self):
        self.reject("native/session_tcp.c", "core->Config.AuthenticateData = NULL;", "(void)context;")

    def test_client_core_wipe(self):
        self.reject("native/session_tcp.c", "xrtSecureZero(core->Output, core->OutputCapacity)", "(void)core")

    def test_client_core_payload(self):
        self.reject("native/session_tcp.c", "tcpSessionWrite(self, next.Data, timer, -1, 0, NULL, &packet)", "0")

    def test_client_core_accept(self):
        self.reject("native/session_tcp.c", "xrtSshClientCoreHostKeyAccept(&self->client->core", "xrtSshClientCoreHostKeyReject(&self->client->core")

    def test_client_core_reject(self):
        self.reject("native/session_tcp.c", "xrtSshClientCoreHostKeyReject(&self->client->core", "xrtSshClientCoreHostKeyAccept(&self->client->core")

    def test_client_core_password_scope(self):
        self.reject("native/session_tcp.c", "xrtSshClientPasswordAuth, &password, kind", "NULL, NULL, kind")

    def test_client_core_identity(self):
        self.reject("native/session_tcp.c", "xl6SshIdentityFields(input, length, view, &identity)", "true")

    def test_client_core_builder(self):
        self.reject("native/session_tcp.c", "xrtSshClientEd25519Auth, &identity, kind", "NULL, NULL, kind")

    def test_identity_mutable(self):
        self.reject("src/identity.xl", "func readPem(Buffer text", "func readPem(string text")

    def test_identity_seed(self):
        self.reject("src/identity.xl", "WireRange Seed", "bytes Seed")

    def test_identity_key(self):
        self.reject("src/identity.xl", "@c_ref(1) @c_bytes_view(2)", "@c_bytes_view(2)")

    def test_identity_next(self):
        self.reject("src/identity.xl", "@c_outputs(-1,3,4)", "@c_outputs(-1,4,3)")

    def test_identity_signature(self):
        self.reject("src/identity.xl", "@c_outputs(-1,6)", "@c_outputs(-1,5)")

    def test_identity_constant(self):
        self.reject("src/identity.xl", "MAGIC_SIZE = 15", "MAGIC_SIZE = 14")

    def test_identity_absolute(self):
        self.reject("include/xlang_xssh_identity.h", "xl6SshMessageRange(input, key.Cipher.Data", "xl6SshMessageRange(key.Blob.Data, key.Cipher.Data")

    def test_identity_preserve(self):
        self.reject("include/xlang_xssh_identity.h", "xrtSetErrorTake(prior);", "xrtClearError();")

    def test_identity_domain(self):
        self.reject("include/xlang_xssh_identity.h", "\"xrt.pem\", XPEM_ERROR_BODY", "\"xrt.crypto\", XPEM_ERROR_BODY")

    def test_identity_error(self):
        self.reject("include/xlang_xssh_identity.h", "code == XSSH_ERROR_PROTOCOL && error", "error")

    def test_identity_decode(self):
        self.reject("include/xlang_xssh_identity.h", "xl6SshPemDecode((xstrview){text, length}, output", "xl6SshPemDecode((xstrview){text, length}, NULL")

    def test_identity_wipe(self):
        self.reject("include/xlang_xssh_identity.h", "xrtSecureZero(output, capacity)", "(void)output")

    def test_identity_overlap(self):
        self.reject("include/xlang_xssh_identity.h", "xrtMemRangesOverlap(text, length, output, capacity)", "false")

    def test_identity_encrypted(self):
        self.reject("include/xlang_xssh_identity.h", "xrtSshPrivateKeyIsEncrypted(&key, encrypted)", "0")

    def test_identity_start(self):
        self.reject("include/xlang_xssh_identity.h", "xrtSshPrivateKeyPublicsInit(&key, &list)", "0")

    def test_identity_position(self):
        self.reject("include/xlang_xssh_identity.h", "cursor->Position > list.Reader.Source.Size", "false")

    def test_identity_count(self):
        self.reject("include/xlang_xssh_identity.h", "list.Remaining = cursor->Remaining;", "list.Remaining = 1;")

    def test_identity_rollback(self):
        self.reject("include/xlang_xssh_identity.h", "*next = *cursor;", "*next = (XL6SshPrivatePublicCursor){0};")

    def test_identity_item(self):
        self.reject("include/xlang_xssh_identity.h", "xl6SshMessageRange(input, item.Data", "xl6SshMessageRange(list.Reader.Source.Data, item.Data")

    def test_identity_retain(self):
        self.reject("include/xlang_xssh_identity.h", "xl6SshMessageRange(input, value.Seed.Data", "xl6SshMessageRange(input, input")

    def test_identity_bounds(self):
        self.reject("include/xlang_xssh_identity.h", "&view->Seed, &key->Seed", "&view->PublicKey, &key->Seed")

    def test_identity_comment(self):
        self.reject("include/xlang_xssh_identity.h", "&view->Comment, &key->Comment", "&view->Seed, &key->Comment")

    def test_identity_raw(self):
        self.reject("include/xlang_xssh_identity.h", "capacity < XSSH_ED25519_SIGNATURE_SIZE", "capacity < 32")

    def test_identity_sign(self):
        self.reject("include/xlang_xssh_identity.h", "xrtSshPrivateKeyEd25519Sign(&key, message, output)", "0")

    def test_identity_write(self):
        self.reject("include/xlang_xssh_identity.h", "xrtSshPrivateKeyEd25519SignatureWrite(&writer, &key, message)", "0")

    def test_reader_init(self):
        self.reject("src/session_tcp.xl", "func readerInit() as bool", "func readerInit() as c_int")

    def test_reader_state(self):
        self.reject("src/session_tcp.xl", "get readerState() as c_uint", "get readerState() as c_size")

    def test_reader_packet(self):
        self.reject("src/session_tcp.xl", "func readerPrepare(c_double", "func readerPrepare(c_size")

    def test_reader_host_output(self):
        self.reject("src/session_tcp.xl", "@c_outputs(-1,3) func readerHostKey", "@c_outputs(-1,2) func readerHostKey")

    def test_reader_session(self):
        self.reject("native/session_tcp.c", "xrtSshSessionReaderInit(&self->reader, NULL, &self->value)", "true")

    def test_reader_pending(self):
        self.reject("native/session_tcp.c", "self->reading && self->reader.State != XSSH_SESSION_READER_IDLE", "false")

    def test_reader_release(self):
        self.reject("native/session_tcp.c", "xrtNetBufSize(&self->reader.HostKey)", "0")

    def test_reader_defer(self):
        self.reject("native/session_tcp.c", "self->reading || !self->bridge.route.ready || self->value.Session.Failed ||\n        self->value.Transport.ReadPending", "false")

    def test_reader_wipe(self):
        self.reject("native/session_tcp.c", "xrtSecureZero(reader->PlainSpan.Data, reader->Need.PlainSize)", "(void)reader")

    def test_reader_capacity(self):
        self.reject("native/session_tcp.c", "reader->Need.PlainSize <= reader->PlainSpan.Size", "true")

    def test_reader_rekey(self):
        self.reject("native/session_tcp.c", "session == &self->value && !readerBusy(self)", "true")

    def test_reader_phase(self):
        self.reject("native/session_tcp.c", "xrtSshSessionReaderSessionConst(&self->reader)", "NULL")

    def test_reader_key(self):
        self.reject("native/session_tcp.c", "host.Size > capacity", "false")

    def test_reader_copy_key(self):
        self.reject("native/session_tcp.c", "memcpy(data, host.Data, host.Size)", "(void)data")

    def test_reader_source(self):
        self.reject("native/session_tcp.c", "const void* base = self->reader.PlainSpan.Data;", "const void* base = NULL;")

    def test_reader_prepare(self):
        self.reject("native/session_tcp.c", "xrtSshSessionReaderPrepare(&self->reader, &self->input, timer, &value)", "XSSH_OK")

    def test_reader_copy(self):
        self.reject("native/session_tcp.c", "used = self->reader.Need.PlainSize;", "used = self->reader.PlainSpan.Size;")

    def test_reader_ready(self):
        self.reject("native/session_tcp.c", "if (self->reader.State != XSSH_SESSION_READER_READY)", "if (false)")

    def test_reader_commit(self):
        self.reject("native/session_tcp.c", "xrtSshSessionReaderCommit(&self->reader, timer, &next)", "XSSH_OK")

    def test_reader_abort(self):
        self.reject("native/session_tcp.c", "xrtSshSessionReaderAbort(&self->reader)", "XSSH_OK")

    def test_reader_exclusive(self):
        self.reject("native/session_tcp.c", "if (readerBusy(self)) return XSSH_ERROR_STATE;", "(void)self;")

    def test_reader_conflict(self):
        self.reject("native/session_tcp.c", "self->reading || !self->bridge.route.ready || self->value.Session.Failed || self->value.Session.ReadPending", "false")

    def test_session_tcp_owned(self):
        self.reject("src/session_tcp.xl", "@lifetime(\"owned\")", "@lifetime(\"callback\")")

    def test_session_tcp_factory(self):
        self.reject("src/session_tcp.xl", "@factory(5,0,", "@factory(4,0,")

    def test_session_tcp_config(self):
        self.reject("src/session_tcp.xl", "@c_ref(0) @c_ref(1)", "@c_ref(0) @c_ref(2)")

    def test_session_tcp_packet(self):
        self.reject("src/session_tcp.xl", "PacketView Transport", "WireRange Transport")

    def test_session_tcp_stream(self):
        self.reject("src/session_tcp.xl", "TcpStream stream", "point stream")

    def test_session_tcp_submit_out(self):
        self.reject("src/session_tcp.xl", "@c_outputs(-1,3) func writeSubmit", "@c_outputs(-1,2) func writeSubmit")

    def test_session_tcp_pad(self):
        self.reject("src/session_tcp.xl", "@c_sync_callback(2", "@c_sync_callback(1")

    def test_session_tcp_token(self):
        self.reject("src/session_tcp.xl", "uint64 token", "c_uint token")

    def test_session_tcp_visit(self):
        self.reject("src/session_tcp.xl", "func withKex(func(KexSessionRef)", "func withKex(func(KexSessionView)")

    def test_session_tcp_slice(self):
        self.reject("include/xlang_xssh_session_tcp.h", "input, length, NULL, timer", "input, 0, NULL, timer")

    def test_session_tcp_standalone(self):
        self.reject("native/session_core.c", "self->state = &root->value;", "self->state = NULL;")

    def test_session_tcp_tail(self):
        self.reject("native/session_core.c", "(uint64*)(root + 1)", "(uint64*)(self + 1)")

    def test_session_tcp_shared_limit(self):
        self.reject("native/transport_tcp.c", "xl6SshTcpLimit(&self->value, limit)", "limit")

    def test_session_tcp_shared_append(self):
        self.reject("native/transport_tcp.c", "xl6SshTcpAppend(&self->input, self->limit, input, length, range)", "XSSH_OK")

    def test_session_tcp_release(self):
        self.reject("native/session_tcp.c", "DestroyUnadopted = destroySessionTcp", "DestroyUnadopted = NULL")

    def test_session_tcp_callback(self):
        self.reject("native/session_tcp.c", "CallEnd = endSessionTcp", "CallEnd = NULL")

    def test_session_tcp_busy(self):
        self.reject("native/session_tcp.c", "if (session->bridge.active)", "if (false)")

    def test_session_tcp_capacity(self):
        self.reject("native/session_tcp.c", "SIZE_MAX - sizeof(XL6SshSessionTcp)", "SIZE_MAX")

    def test_session_tcp_pool(self):
        self.reject("native/session_tcp.c", "&self->value, NULL, &settings, timer", "&self->value, pool, &settings, timer")

    def test_session_tcp_route(self):
        self.reject("native/session_tcp.c", "ChannelUserData = &route->channels", "ChannelUserData = NULL")

    def test_session_tcp_channels(self):
        self.reject("native/session_tcp.c", "xrtSshChannelsClear(&self->bridge.route.channels)", "(void)self")

    def test_session_tcp_replies(self):
        self.reject("native/session_tcp.c", "xrtSshReplyQueueInit(&route->replies, tokens, capacity)", "true")

    def test_session_tcp_session(self):
        self.reject("native/session_tcp.c", "self->bridge.state = xrtSshSessionTcpCore(&self->value);", "self->bridge.state = NULL;")

    def test_session_tcp_host(self):
        self.reject("native/session_tcp.c", "host.Data = bridge->host[next];", "host.Data = NULL;")

    def test_session_tcp_slot(self):
        self.reject("native/session_tcp.c", "if (code == XSSH_OK) bridge->slot", "if (true) bridge->slot")

    def test_session_tcp_scope(self):
        self.reject("native/session_tcp.c", "xl6SshSessionCoreKex(&self->bridge, visit, context)", "true")

    def test_session_tcp_pending(self):
        self.reject("native/session_tcp.c", "!transport->ReadPending && !transport->WritePending", "true")

    def test_session_tcp_feed(self):
        self.reject("native/session_tcp.c", "xl6SshTcpAppend(&self->input, self->limit", "xl6SshTcpAppend(&self->input, SIZE_MAX")

    def test_session_tcp_offset(self):
        self.reject("native/session_tcp.c", "xl6SshMessageRange(front.Data, value.Data", "xl6SshMessageRange(value.Data, value.Data")

    def test_session_tcp_range(self):
        self.reject("native/session_tcp.c", "xl6SshMessagePayload(input, length, range, &payload)", "xl6SshMessagePayload(input, length, NULL, &payload)")

    def test_session_tcp_target(self):
        self.reject("native/session_tcp.c", "payload, local, &channel, &queue", "payload, -1, &channel, &queue")

    def test_session_tcp_padding(self):
        self.reject("native/session_tcp.c", "xl6SshPaddingInvoke, source", "NULL, NULL")

    def test_session_tcp_forget(self):
        self.reject("native/session_tcp.c", "self->value.Session.WritePayload = (xbytesview){0};", "(void)self;")

    def test_session_tcp_visit_stream(self):
        self.reject("native/session_tcp.c", "xl6ForeignTcpVisitV1(owner, submitSession, &call)", "true")

    def test_session_tcp_send(self):
        self.reject("native/session_tcp.c", "call->session, stream, call->timer", "call->session, NULL, call->timer")

    def test_session_tcp_timer(self):
        self.reject("native/session_tcp.c", "timer >= 0.0 && timer <= DBL_MAX", "true")

    def test_session_tcp_closed(self):
        self.reject("native/session_tcp.c", "self->value.Transport.Core.State.Phase == XSSH_TRANSPORT_CLOSED", "false")

    def test_session_tcp_opened(self):
        self.reject("native/session_tcp.c", "call.result == XNET_RESULT_OK && opening", "opening")

    def test_session_tcp_workspace(self):
        self.reject("native/session_tcp.c", "need.WireSize > xrtNetBufSize(&self->input)", "false")

    def test_session_tcp_limit(self):
        self.reject("native/session_tcp.c", "need.PlainSize > self->limit", "false")

    def test_session_tcp_size(self):
        self.reject("native/session_tcp.c", "self->used = need.PlainSize;", "self->used = self->capacity;")

    def test_session_tcp_wipe(self):
        self.reject("native/session_tcp.c", "xrtSecureZero(self->plain, self->used)", "(void)self")

    def test_session_tcp_read(self):
        self.reject("native/session_tcp.c", "self->plain, self->used,", "NULL, 0,")

    def test_session_tcp_peer(self):
        self.reject("native/session_tcp.c", "sizeof(self->bridge.access.peer)", "0")

    def test_session_tcp_front(self):
        self.reject("native/session_tcp.c", "front.Size < self->value.Transport.ReadSize", "false")

    def test_session_tcp_decoded(self):
        self.reject("native/session_tcp.c", "xl6SshOffsets(&value.Transport, base)", "xl6SshOffsets(&value.Transport, NULL)")

    def test_session_tcp_project(self):
        self.reject("native/session_tcp.c", "xl6SshSessionProject(&self->bridge, base", "xl6SshSessionProject(&self->bridge, NULL")

    def test_session_tcp_copy(self):
        self.reject("native/session_tcp.c", "range->Size > count - range->Offset", "range->Size > count")

    def test_session_tcp_copy_length(self):
        self.reject("native/session_tcp.c", "range->Size > capacity", "false")

    def test_session_tcp_copy_offset(self):
        self.reject("native/session_tcp.c", "memcpy(data, plain + range->Offset", "memcpy(data, plain")

    def test_session_tcp_read_commit(self):
        self.reject("native/session_tcp.c", "xrtSshSessionTcpReadCommit(&self->value, timer", "xrtSshSessionTcpReadCommit(&self->value, 0")

    def test_transport_tcp_owned(self):
        self.reject("src/transport_tcp.xl", "@lifetime(\"owned\")", "@lifetime(\"callback\")")

    def test_transport_tcp_factory(self):
        self.reject("src/transport_tcp.xl", "@factory(3,0,", "@factory(2,0,")

    def test_transport_tcp_role(self):
        self.reject("src/transport_tcp.xl", "c_uint Role", "c_size Role")

    def test_transport_tcp_packet(self):
        self.reject("src/transport_tcp.xl", "PacketView, bool", "PacketView, c_size")

    def test_transport_tcp_stream(self):
        self.reject("src/transport_tcp.xl", "TcpStream stream", "point stream")

    def test_transport_tcp_submit_out(self):
        self.reject("src/transport_tcp.xl", "@c_outputs(-1,3) func writeSubmit", "@c_outputs(-1,2) func writeSubmit")

    def test_transport_tcp_pad(self):
        self.reject("src/transport_tcp.xl", "@c_sync_callback(2", "@c_sync_callback(1")

    def test_transport_tcp_slice(self):
        self.reject("include/xlang_xssh_transport_tcp.h", "input, length, NULL, timer", "input, 0, NULL, timer")

    def test_transport_tcp_release(self):
        self.reject("native/transport_tcp.c", "DestroyUnadopted = destroyTransportTcp", "DestroyUnadopted = NULL")

    def test_transport_tcp_callback(self):
        self.reject("native/transport_tcp.c", "CallEnd = endTransportTcp", "CallEnd = NULL")

    def test_transport_tcp_busy(self):
        self.reject("native/transport_tcp.c", "if (core->active)", "if (false)")

    def test_transport_tcp_capacity(self):
        self.reject("native/transport_tcp.c", "(uint64)transport->Core.Codec.MaxPacketSize", "transport->Core.Codec.MaxPacketSize")

    def test_transport_tcp_pool(self):
        self.reject("native/transport_tcp.c", "&self->value, NULL, config, timer", "&self->value, pool, config, timer")

    def test_transport_tcp_pending(self):
        self.reject("native/transport_tcp.c", "self->value.ReadPending || self->value.WritePending", "self->value.ReadPending")

    def test_transport_tcp_feed(self):
        self.reject("native/transport_tcp.c", "data.Size > limit - used", "data.Size > limit")

    def test_transport_tcp_freeze(self):
        self.reject("native/transport_tcp.c", "!self->ready || self->value.ReadPending", "!self->ready")

    def test_transport_tcp_reserve(self):
        self.reject("native/transport_tcp.c", "xrtNetBufReserve(queue, data.Size", "xrtNetBufReserve(queue, 1")

    def test_transport_tcp_banner(self):
        self.reject("native/transport_tcp.c", "state->Phase != XSSH_TRANSPORT_IDENTIFICATION || state->LocalIdentification", "false")

    def test_transport_tcp_peer(self):
        self.reject("native/transport_tcp.c", "state->Phase != XSSH_TRANSPORT_IDENTIFICATION || state->PeerIdentification", "false")

    def test_transport_tcp_offset(self):
        self.reject("native/transport_tcp.c", "xl6SshMessageRange(front.Data, view.Data", "xl6SshMessageRange(view.Data, view.Data")

    def test_transport_tcp_range(self):
        self.reject("native/transport_tcp.c", "xl6SshMessagePayload(input, length, range, &payload)", "xl6SshMessagePayload(input, length, NULL, &payload)")

    def test_transport_tcp_padding(self):
        self.reject("native/transport_tcp.c", "xl6SshPaddingInvoke, &source", "NULL, NULL")

    def test_transport_tcp_visit(self):
        self.reject("native/transport_tcp.c", "xl6ForeignTcpVisitV1(owner, submitTransport, &call)", "true")

    def test_transport_tcp_send(self):
        self.reject("native/transport_tcp.c", "call->transport, stream, call->timer", "call->transport, NULL, call->timer")

    def test_transport_tcp_timer(self):
        self.reject("native/transport_tcp.c", "timer >= 0.0 && timer <= DBL_MAX", "true")

    def test_transport_tcp_closed(self):
        self.reject("native/transport_tcp.c", "self->value.Core.State.Phase == XSSH_TRANSPORT_CLOSED", "false")

    def test_transport_tcp_read(self):
        self.reject("native/transport_tcp.c", "plain, capacity, timer", "plain, 0, timer")

    def test_transport_tcp_workspace(self):
        self.reject("native/transport_tcp.c", "xl6SshOffsets(&value, plain)", "xl6SshOffsets(&value, NULL)")

    def test_transport_tcp_front(self):
        self.reject("native/transport_tcp.c", "xl6SshOffsets(&value, front.Data)", "xl6SshOffsets(&value, NULL)")

    def test_transport_tcp_decoded(self):
        self.reject("native/transport_tcp.c", "*decoded = true;", "*decoded = false;")

    def test_transport_tcp_copy(self):
        self.reject("native/transport_tcp.c", "range->Size > count - range->Offset", "range->Size > count")

    def test_transport_tcp_size(self):
        self.reject("native/transport_tcp.c", "range->Size > capacity", "false")

    def test_transport_tcp_read_commit(self):
        self.reject("native/transport_tcp.c", "xrtSshTransportTcpReadCommit(&self->value, timer", "xrtSshTransportTcpReadCommit(&self->value, 0")

    def test_session_core_owned(self):
        self.reject("src/session_core.xl", "@lifetime(\"owned\")", "@lifetime(\"callback\")")

    def test_session_core_factory(self):
        self.reject("src/session_core.xl", "@factory(4,0,", "@factory(3,0,")

    def test_session_core_bind_size(self):
        self.reject("src/session_core.xl", "@c_outputs(-1,5) func writeBind", "@c_outputs(-1,6) func writeBind")

    def test_session_core_packet(self):
        self.reject("src/session_core.xl", "WireRange Payload", "bytes Payload")

    def test_session_core_kex_view(self):
        self.reject("src/session_core.xl", "func inspectKex(func(KexSessionView)", "func inspectKex(func(KexSessionRef)")

    def test_session_core_token_width(self):
        self.reject("src/session_core.xl", "uint64 token", "c_uint token")

    def test_session_core_auth_policy(self):
        self.reject("src/session_core.xl", "@c_ref(1) func authBegin", "@c_ref(0) func authBegin")

    def test_session_core_release(self):
        self.reject("native/session_core.c", "DestroyUnadopted = destroySessionCore", "DestroyUnadopted = NULL")

    def test_session_core_callback(self):
        self.reject("native/session_core.c", "CallEnd = endSessionCore", "CallEnd = NULL")

    def test_session_core_busy(self):
        self.reject("native/session_core.c", "if (session->active)", "if (false)")

    def test_session_core_capacity(self):
        self.reject("native/session_core.c", "SIZE_MAX - sizeof(XL6SshSessionRoot)", "SIZE_MAX")

    def test_session_core_retain(self):
        self.reject("native/session_core.c", "xl6SshPoolAcquire(pool)", "NULL")

    def test_session_core_queue(self):
        self.reject("native/session_core.c", "&route->replies, tokens, capacity", "&route->replies, tokens, 0")

    def test_session_core_store(self):
        self.reject("native/session_core.c", "route->state = &self->state->Connection;", "route->state = NULL;")

    def test_session_core_clear(self):
        self.reject("native/session_core.c", "xrtSshChannelsClear(&self->route.channels);", "(void)self;")

    def test_session_core_slot(self):
        self.reject("native/session_core.c", "if (code == XSSH_OK) self->slot", "if (true) self->slot")

    def test_session_core_host(self):
        self.reject("native/session_core.c", "host.Data = self->host[next];", "host.Data = NULL;")

    def test_session_core_inspect(self):
        self.reject("native/session_core.c", "xrtSshKexExchangeSessionConst(exchange)", "NULL")

    def test_session_core_expire(self):
        self.reject("native/session_core.c", "self->access.writable = NULL;", "(void)self;")

    def test_session_core_clock(self):
        self.reject("native/session_core.c", "xrtSshAuthSessionCheck(auth, timer, &result)", "XSSH_OK")

    def test_session_core_budget(self):
        self.reject("native/session_core.c", "xrtSshAuthSessionBudget(auth, budget)", "XSSH_OK")

    def test_session_core_lock(self):
        self.reject("native/session_core.c", "!self->state->WritePending && !self->state->ReadPending", "true")

    def test_session_core_target(self):
        self.reject("native/session_core.c", "payload, local, &channel, &queue", "payload, -1, &channel, &queue")

    def test_session_core_wire(self):
        self.reject("native/session_core.c", "xrtMemRangesOverlap(wire, capacity, payload.Data, payload.Size)", "false")

    def test_session_core_peer(self):
        self.reject("native/session_core.c", "self->access.peer, sizeof(self->access.peer)", "NULL, 0")

    def test_session_core_copy(self):
        self.reject("native/session_core.c", "memcpy(self->staged, payload.Data, payload.Size)", "(void)0")

    def test_session_core_staged(self):
        self.reject("native/session_core.c", "payload.Data = self->staged;", "(void)self;")

    def test_session_core_wipe(self):
        self.reject("native/session_core.c", "xrtSecureZero(self->staged, self->used);", "(void)self;")

    def test_session_core_forget(self):
        self.reject("native/session_core.c", "self->state->WritePayload = (xbytesview){0};", "(void)self;")

    def test_session_core_bound(self):
        self.reject("native/session_core.c", "!self->staged || !self->state->WritePending", "!self->staged && !self->state->WritePending")

    def test_session_core_bind(self):
        self.reject("native/session_core.c", "xrtSshSessionCoreWriteBind(self->state, &core->value, payload)", "XSSH_OK")

    def test_session_core_rollback(self):
        self.reject("native/session_core.c", "xl6SshSessionCoreWriteAbort(self, core) != XSSH_OK", "false")

    def test_session_core_open(self):
        self.reject("native/session_core.c", "opening->UserData = &self->route;", "opening->UserData = self;")

    def test_session_core_read(self):
        self.reject("native/session_core.c", "packet->Auth = value->Message.Auth;", "packet->Auth = 0;")

    def test_session_core_connection(self):
        self.reject("native/session_core.c", "xl6SshConnectionProject(&self->route, input", "xl6SshConnectionProject(&self->route, NULL")

    def test_session_core_abort(self):
        self.reject("native/session_core.c", "xrtSshSessionCoreReadAbort(self->state)", "XSSH_OK")

    def test_session_core_forget_request(self):
        self.reject("native/session_core.c", "self->state->Auth.Request = (", "self->state->Auth.Other = (")

    def test_session_core_forget_failure(self):
        self.reject("native/session_core.c", "self->state->Auth.Failure = (", "self->state->Auth.Other = (")

    def test_session_core_forget_banner(self):
        self.reject("native/session_core.c", "self->state->Auth.Banner = (", "self->state->Auth.Other = (")

    def test_session_core_forget_method(self):
        self.reject("native/session_core.c", "self->state->Auth.Method = (", "self->state->Auth.Other = (")

    def test_connection_session_owner(self):
        self.reject("src/connection.xl", "@lifetime(\"owned\")", "@lifetime(\"borrowed\")")

    def test_connection_session_signed(self):
        self.reject("src/connection.xl", "int64 local=-1", "c_uint local=0")

    def test_connection_session_output(self):
        self.reject("src/connection.xl", "@c_outputs(-1,5)", "@c_outputs(-1,4)")

    def test_connection_session_view(self):
        self.reject("src/connection.xl", "WireRange Name", "bytes Name")

    def test_connection_session_token(self):
        self.reject("include/xlang_xssh_connection.h", "input, length, NULL, local, token", "input, length, NULL, local, 0")

    def test_connection_session_result(self):
        self.reject("include/xlang_xssh_connection.h", "input, length, NULL, result", "input, length, NULL, NULL")

    def test_connection_session_adoption(self):
        self.reject("native/connection.c", "DestroyUnadopted = destroyConnectionSession", "DestroyUnadopted = NULL")

    def test_connection_session_overflow(self):
        self.reject("native/connection.c", "SIZE_MAX - sizeof(XL6SshConnectionRoot)", "SIZE_MAX")

    def test_connection_session_resolver(self):
        self.reject("native/connection.c", "xrtSshChannelsResolve,", "NULL,")

    def test_connection_session_queue(self):
        self.reject("native/connection.c", "self->replies, tokens, replies", "self->replies, tokens, 0")

    def test_connection_session_teardown(self):
        self.reject("native/connection.c", "xrtSshChannelsClear(&self->channels);", "(void)self;")

    def test_connection_session_read_lock(self):
        self.reject("native/connection.c", "self->state->ReadPending == XSSH_CONNECTION_PACKET_NONE", "true")

    def test_connection_session_write_lock(self):
        self.reject("native/connection.c", "self->state->WritePending == XSSH_CONNECTION_PACKET_NONE", "true")

    def test_connection_session_opening(self):
        self.reject("native/connection.c", "if (code == XSSH_OK && opening)", "if (opening)")

    def test_connection_session_discard(self):
        self.reject("native/connection.c", "channel->UserData || xrtSshChannelCorePhase", "xrtSshChannelCorePhase")

    def test_connection_session_duplicate(self):
        self.reject("native/connection.c", "XSSH_MSG_CHANNEL_OPEN && channel->UserData", "XSSH_MSG_CHANNEL_OPEN && false")

    def test_connection_session_expected(self):
        self.reject("native/connection.c", "((xsshchannel*)self->state->Channel)->UserData != self", "false")

    def test_connection_session_lookup(self):
        self.reject("native/connection.c", "(uint32)local);", "0);")

    def test_connection_session_limit(self):
        self.reject("native/connection.c", "capacity > channel->ReplyLimit", "capacity > SIZE_MAX")

    def test_connection_session_consume(self):
        self.reject("native/connection.c", "xrtSshChannelCoreDataConsume(&channel->Core, amount)", "XSSH_OK")

    def test_connection_session_channel(self):
        self.reject("native/connection.c", "if (request.WantReply) *replies", "if (true) *replies")

    def test_connection_session_reset(self):
        self.reject("native/connection.c", "*result = (XL6SshConnectionPacket){0};", "(void)result;")

    def test_connection_session_reply(self):
        self.reject("native/connection.c", "if (packet->HasReplyToken) result->ReplyToken", "if (true) result->ReplyToken")

    def test_connection_session_adjust(self):
        self.reject("native/connection.c", "case XSSH_CONNECTION_PACKET_CHANNEL_ADJUST:", "case 7:")

    def test_connection_session_global(self):
        self.reject("native/connection.c", "message->GlobalSuccess.Data", "message->GlobalRequest.Name.Data")

    def test_connection_session_extended(self):
        self.reject("native/connection.c", "message->ChannelExtendedData.Data.Size", "0")

    def test_connection_session_failure(self):
        self.reject("native/connection.c", "message->ChannelOpenFailure.Language.Data", "input")

    def test_connection_session_requested(self):
        self.reject("native/connection.c", "message->ChannelRequest.Fields.Size", "length")

    def test_connection_session_accept(self):
        self.reject("native/connection.c", "open.MaxPacket = packet->MaxPacket;", "open.MaxPacket = 0;")

    def test_connection_session_commit(self):
        self.reject("native/connection.c", "xrtSshConnectionSessionReadCommit", "xrtSshConnectionSessionWriteCommit")

    def test_connection_session_abort(self):
        self.reject("native/connection.c", "xrtSshConnectionSessionWriteAbort", "xrtSshConnectionSessionReadAbort")

    def test_forward_header_size(self):
        self.reject("include/xlang_xssh_forward.h", "*next = writer.Size;", "*next = size;")

    def test_forward_header_type(self):
        self.reject("include/xlang_xssh_forward.h", "xrtSshTcpipForwardCancelRead(&envelope, &value);", "xrtSshTcpipForwardRead(&envelope, &value);")

    def test_forward_header_bounded(self):
        self.reject("include/xlang_xssh_forward.h", "xl6SshMessagePayload(input, length, range, &payload)", "xl6SshMessagePayload(input, length, NULL, &payload)")

    def test_forward_header_view(self):
        self.reject("include/xlang_xssh_forward.h", "value.Address.Data, value.Address.Size", "value.Address.Data, 0")

    def test_forward_header_origin(self):
        self.reject("include/xlang_xssh_forward.h", "value.Originator.Data, value.Originator.Size", "value.Host.Data, value.Host.Size")

    def test_forward_header_port(self):
        self.reject("include/xlang_xssh_forward.h", "result->OriginatorPort = value.OriginatorPort", "result->OriginatorPort = value.Port")

    def test_forward_header_window(self):
        self.reject("include/xlang_xssh_forward.h", "result->Window = envelope.Window", "result->Window = envelope.MaxPacket")

    def test_forward_header_sender(self):
        self.reject("include/xlang_xssh_forward.h", "result->Sender = envelope.Sender", "result->Sender = 0")

    def test_forward_header_channel(self):
        self.reject("include/xlang_xssh_forward.h", "xrtSshForwardedTcpipOpenRead(&envelope, &value)", "xrtSshDirectTcpipOpenRead(&envelope, &value)")

    def test_forward_header_envelope(self):
        self.reject("include/xlang_xssh_forward.h", "xrtSshGlobalRequestRead(payload, &envelope)", "XSSH_OK")

    def test_forward_header_initial(self):
        self.reject("include/xlang_xssh_forward.h", "*result = (XL6SshTcpipOpen){0};", "(void)result;")

    def test_forward_xl_originator(self):
        self.reject("src/forward.xl", "@c_bytes_view(6)", "@c_bytes_view(5)")

    def test_forward_xl_type(self):
        self.reject("src/forward.xl", "\"forwarded-tcpip\"", "\"direct-tcpip\"")

    def test_forward_xl_count(self):
        self.reject("src/forward.xl", "@c_outputs(-1,10)", "@c_outputs(-1,9)")

    def test_login_ownership(self):
        self.reject("src/auth_session.xl", "@lifetime(\"owned\")", "@lifetime(\"borrowed\")")

    def test_login_decision(self):
        self.reject("src/auth_session.xl", "@c_outputs(-1,2) func check", "@c_outputs(2,-1) func check")

    def test_login_read_timer(self):
        self.reject("src/auth_session.xl", "c_double timerSeconds) as (c_int, c_uint)", "c_int timerSeconds) as (c_int, c_uint)")

    def test_login_close(self):
        self.reject("src/auth_session.xl", "@c_control(0)", "@c_control(1)")

    def test_login_transport_payload(self):
        self.reject("src/transport_core.xl", "@c_outputs(-1,8) func writePrepare(Buffer", "@c_outputs(-1,7) func writePrepare(Buffer")

    def test_login_transport_range(self):
        self.reject("include/xlang_xssh_transport_core.h", "xl6SshMessagePayload(input, length, range, &payload)", "xl6SshMessagePayload(input, length, NULL, &payload)")

    def test_login_adopt(self):
        self.reject("native/auth_session.c", "DestroyUnadopted = destroyAuthSession", "DestroyUnadopted = NULL")

    def test_login_cleanup(self):
        self.reject("native/auth_session.c", "xrtSshAuthSessionClear(&self->value);", "(void)self;")

    def test_login_copy(self):
        self.reject("native/auth_session.c", "projectIncoming(self, data, kind);", "projectIncoming(self, payload.Data, kind);")

    def test_login_packet(self):
        self.reject("native/auth_session.c", "*packet = XSSH_AUTH_SESSION_PACKET_NONE", "*packet = XSSH_AUTH_SESSION_PACKET_SUCCESS")

    def test_login_partial(self):
        self.reject("native/auth_session.c", "value.PartialSuccess;", "true;")

    def test_login_project_failure(self):
        self.reject("native/auth_session.c", "xrtSshAuthSessionFail(&self->value);", "return XSSH_OK;")

    def test_login_user(self):
        self.reject("native/auth_session.c", "value.User.Data", "value.Service.Data")

    def test_login_method(self):
        self.reject("native/auth_session.c", "value.Method.Data", "value.User.Data")

    def test_login_banner(self):
        self.reject("native/auth_session.c", "value.Message.Size", "value.Language.Size")

    def test_login_forget_request(self):
        self.reject("native/auth_session.c", "self->value.Request = (", "self->value.Other = (")

    def test_login_pending_request(self):
        self.reject("include/xlang_xssh_auth_session.h", "self->value.ReadPending != XSSH_AUTH_SESSION_PACKET_REQUEST", "false")

    def test_login_forget_failure(self):
        self.reject("native/auth_session.c", "self->value.Failure = (", "self->value.Other = (")

    def test_login_pending_failure(self):
        self.reject("include/xlang_xssh_auth_session.h", "self->value.ReadPending != XSSH_AUTH_SESSION_PACKET_FAILURE", "false")

    def test_login_forget_method(self):
        self.reject("native/auth_session.c", "self->value.Method = (", "self->value.Other = (")

    def test_login_pending_method(self):
        self.reject("include/xlang_xssh_auth_session.h", "self->value.ReadPending != XSSH_AUTH_SESSION_PACKET_METHOD", "false")

    def test_login_forget_banner(self):
        self.reject("native/auth_session.c", "self->value.Banner = (", "self->value.Other = (")

    def test_login_pending_banner(self):
        self.reject("include/xlang_xssh_auth_session.h", "self->value.ReadPending != XSSH_AUTH_SESSION_PACKET_BANNER", "false")

    def test_login_init(self):
        self.reject("include/xlang_xssh_auth_session.h", "&core->value, policy, timer", "&core->value, NULL, timer")

    def test_login_timer(self):
        self.reject("include/xlang_xssh_auth_session.h", "xrtSshAuthSessionCheck(&self->value, timer, &result)", "xrtSshAuthSessionCheck(&self->value, 0, &result)")

    def test_login_commit(self):
        self.reject("include/xlang_xssh_auth_session.h", "xrtSshAuthSessionReadCommit", "xrtSshAuthSessionWriteCommit")

    def test_login_abort(self):
        self.reject("include/xlang_xssh_auth_session.h", "xrtSshAuthSessionReadAbort", "xrtSshAuthSessionWriteAbort")

    def test_login_range(self):
        self.reject("include/xlang_xssh_auth_session.h", "xl6SshMessagePayload(data, length, range, &payload)", "xl6SshMessagePayload(data, length, NULL, &payload)")

    def test_method_password_optional(self):
        self.reject("include/xlang_xssh_auth.h", "if (value.Change) result->NewPassword", "result->NewPassword")

    def test_method_signature_optional(self):
        self.reject("include/xlang_xssh_auth.h", "if (value.HasSignature) result->Signature", "result->Signature")

    def test_method_new_password(self):
        self.reject("include/xlang_xssh_auth.h", "newPassword, newPasswordSize", "password, passwordSize")

    def test_method_key_fields(self):
        self.reject("include/xlang_xssh_auth.h", "value.PublicKey.Data, value.PublicKey.Size", "value.User.Data, value.User.Size")

    def test_method_client_identity(self):
        self.reject("include/xlang_xssh_auth.h", "value.ClientUser.Data", "value.User.Data")

    def test_method_key_status(self):
        self.reject("include/xlang_xssh_auth.h", "result->HasSignature = value.HasSignature", "result->HasSignature = true")

    def test_method_password_kind(self):
        self.reject("include/xlang_xssh_auth.h", "result->Change = value.Change", "result->Change = false")

    def test_method_host_name(self):
        self.reject("include/xlang_xssh_auth.h", "value.HostName.Data, value.HostName.Size", "value.User.Data, value.User.Size")

    def test_method_host_sign(self):
        self.reject("include/xlang_xssh_auth.h", "publicKey, hostName, clientUser);", "publicKey, clientUser, hostName);")

    def test_method_key_sign(self):
        self.reject("include/xlang_xssh_auth.h", "&writer, sessionId, user, algorithm, publicKey);", "&writer, publicKey, user, algorithm, sessionId);")

    def test_method_signature_data(self):
        self.reject("include/xlang_xssh_auth.h", "value.Signature.Data", "value.PublicKey.Data")

    def test_method_key_parse(self):
        self.reject("include/xlang_xssh_auth.h", "xrtSshAuthPublicKeyOkRead(payload, &value)", "xrtSshAuthPublicKeyRead(payload, &value)")

    def test_auth_policy_timer(self):
        self.reject("src/auth.xl", "int64 TimeoutMs", "c_uint TimeoutMs")

    def test_auth_reserve_output(self):
        self.reject("src/auth.xl", "@c_outputs(-1,4,5)", "@c_outputs(-1,5,4)")

    def test_auth_prompt_pair(self):
        self.reject("src/auth.xl", "@c_array_group(5,4,2,\"size_t\",6)", "@c_array_group(5,4,2,\"size_t\",7)")

    def test_auth_array_length(self):
        self.reject("src/auth.xl", "@c_array_group(2,1,1,\"size_t\",2)", "@c_array_group(2,1,1,\"size_t\",3)")

    def test_auth_echo(self):
        self.reject("src/auth.xl", "@c_array_field(5,\"Echo\",1", "@c_array_field(5,\"Echo\",0")

    def test_auth_count(self):
        self.reject("src/auth.xl", "c_uint Count", "c_size Count")

    def test_auth_constants(self):
        self.reject("src/auth.xl", "XSSH_AUTH_DEFAULT_TIMEOUT_MS = 600000", "XSSH_AUTH_DEFAULT_TIMEOUT_MS = 600")

    def test_auth_guard(self):
        self.reject("src/auth.xl", "@c_output(0) func policyInit", "@c_output(1) func policyInit")

    def test_auth_readonly_range(self):
        self.reject("src/auth.xl", "@c_ref(1) @c_outputs(-1,3)", "@c_ref(0) @c_outputs(-1,3)")

    def test_auth_result(self):
        self.reject("include/xlang_xssh_auth.h", "*next = writer.Size;", "*next = size;")

    def test_auth_payload(self):
        self.reject("include/xlang_xssh_auth.h", "!xl6SshMessagePayload(input, length, range, &payload)", "false")

    def test_auth_request(self):
        self.reject("include/xlang_xssh_auth.h", "value.Fields.Data, value.Fields.Size", "value.User.Data, value.User.Size")

    def test_auth_banner(self):
        self.reject("include/xlang_xssh_auth.h", "value.Message.Data", "value.Language.Data")

    def test_auth_next(self):
        self.reject("include/xlang_xssh_auth.h", "cursor->Position > payload.Size", "cursor->Position < payload.Size")

    def test_auth_item(self):
        self.reject("include/xlang_xssh_auth.h", "result->Echo = entry.Echo", "result->Echo = false")

    def test_auth_prefix(self):
        self.reject("include/xlang_xssh_auth.h", "cursor->Position < 17", "cursor->Position < 5")

    def test_auth_reserve(self):
        self.reject("include/xlang_xssh_auth.h", "kind, bytes, timer, &value", "kind, bytes, 0, &value")

    def test_auth_policy(self):
        self.reject("include/xlang_xssh_auth.h", "xrtSshAuthGuardInit(state, policy, timer)", "xrtSshAuthGuardInit(state, NULL, timer)")

    def test_auth_decision(self):
        self.reject("include/xlang_xssh_auth.h", "xsshauthguarddecision value = XSSH_AUTH_GUARD_DISCONNECT", "xsshauthguarddecision value = XSSH_AUTH_GUARD_ALLOW")

    def test_auth_response(self):
        self.reject("include/xlang_xssh_auth.h", "payload.Data[0] != XSSH_MSG_USERAUTH_INFO_RESPONSE", "false")

    def test_auth_failure(self):
        self.reject("include/xlang_xssh_auth.h", "result->PartialSuccess = value.PartialSuccess", "result->PartialSuccess = false")

    def test_auth_cursor(self):
        self.reject("include/xlang_xssh_auth.h", "next->Position = value.Reader.Position", "next->Position = cursor->Position")

    def test_auth_version(self):
        self.reject("include/xlang_xssh_auth.h", "range ? *range : (XL6SshRange){0, length}", "(XL6SshRange){0, length}")

    def test_auth_array(self):
        self.reject("include/xlang_xssh_auth.h", "xrtSshAuthKeyboardResponseWrite(&writer, responses, count)", "xrtSshAuthKeyboardResponseWrite(&writer, responses, 0)")

    def test_session_ownership(self):
        self.reject("src/kex_session.xl", "@lifetime(\"owned\")", "@lifetime(\"borrowed\")")

    def test_session_constructor(self):
        self.reject("src/kex_session.xl", "@factory(1,0,_dropKexSession)", "@factory(0,0,_dropKexSession)")

    def test_session_secret(self):
        self.reject("src/kex_session.xl", "@c_span(6,", "@c_span(5,")

    def test_session_read_range(self):
        self.reject("src/kex_session.xl", "@c_ref(2)", "@c_ref(1)")

    def test_session_event(self):
        self.reject("src/kex_session.xl", "XSSH_KEX_EVENT_COMPLETE = 10", "XSSH_KEX_EVENT_COMPLETE = 9")

    def test_session_role(self):
        self.reject("native/kex_session.c", "xrtSshKexSessionInit(&self->value, (xsshrole)role)", "xrtSshKexSessionInit(&self->value, XSSH_ROLE_SERVER)")

    def test_session_drop(self):
        self.reject("native/kex_session.c", ".DestroyUnadopted = destroyKexSession", ".DestroyUnadopted = NULL")

    def test_session_clear(self):
        self.reject("native/kex_session.c", "xrtSshKexSessionClear(&self->value);", "")

    def test_session_size_overflow(self):
        self.reject("native/kex_session.c", "SIZE_MAX - size", "SIZE_MAX + size")

    def test_session_storage(self):
        self.reject("native/kex_session.c", "self->backing == self->local[0]", "self->backing != self->local[0]")

    def test_session_server_key(self):
        self.reject("native/kex_session.c", "host.Data = next + size", "host.Data = next")

    def test_session_transcript(self):
        self.reject("native/kex_session.c", "&packed, host, *key", "&original, host, *key")

    def test_session_failure(self):
        self.reject("native/kex_session.c", "releaseTranscript(self, next);", "releaseTranscript(self, self->backing);")

    def test_session_peer(self):
        self.reject("native/kex_session.c", "sizeof(self->peer)", "sizeof(self)")

    def test_session_length(self):
        self.reject("native/kex_session.c", "length != XSSH_CURVE25519_PRIVATE_SIZE", "length == XSSH_CURVE25519_PRIVATE_SIZE")

    def test_session_short(self):
        self.reject("include/xlang_xssh_kex_session.h", "length < view->Size", "length > view->Size")

    def test_session_selection(self):
        self.reject("include/xlang_xssh_kex_session.h", "value.CipherServerToClient.Data", "value.CipherClientToServer.Data")

    def test_session_method(self):
        self.reject("include/xlang_xssh_kex_session.h", "xrtSshKexSessionActivateRead", "xrtSshKexSessionActivateWrite")

    def test_session_diagnostics(self):
        self.reject("include/xlang_xssh_kex_session.h", "xrtSetErrorTake(prior)", "xrtClearError()")

    def test_session_session_id(self):
        self.reject("include/xlang_xssh_kex_session.h", "xrtSshKexSessionId", "xrtSshKexSessionExchangeHash")

    def test_session_complete(self):
        self.reject("include/xlang_xssh_kex_session.h", "xrtSshKexSessionComplete", "xrtSshKexSessionEvent")

    def test_session_pending(self):
        self.reject("include/xlang_xssh_kex_session.h", "return self->view->ReadPending", "return self->view->WritePending")

    def test_kex_method_inventory_order(self):
        from check_xssh_kex_method import render
        saved = json.loads(json.dumps(self.table, sort_keys=True))
        self.assertEqual(render(self.table), render(saved))

    def test_kex_method_size(self):
        self.reject("src/kex_method.xl", "XSSH_CURVE25519_SHARED_SIZE = 32", "XSSH_CURVE25519_SHARED_SIZE = 31")

    def test_kex_method_offset(self):
        self.reject("src/kex_method.xl", "WireRange ServerHostKey", "c_size ServerHostKey")

    def test_kex_method_erase(self):
        self.reject("src/kex_method.xl", "xrtSecureZero", "other")

    def test_kex_method_output(self):
        self.reject("src/kex_method.xl", "@c_outputs(-1,7,8)", "@c_outputs(-1,8,7)")

    def test_kex_method_input(self):
        self.reject("src/kex_method.xl", "@c_bytes_view(6)", "@c_bytes_view(5)")

    def test_kex_method_init(self):
        self.reject("include/xlang_xssh_kex_method.h", "result->ClientPublic = xl6SshMessageRange(input", "result->ClientPublic = xl6SshMessageRange(payload.Data")

    def test_kex_method_reply(self):
        self.reject("include/xlang_xssh_kex_method.h", "value.Signature.Data", "value.ServerPublic.Data")

    def test_kex_method_range(self):
        self.reject("include/xlang_xssh_kex_method.h", "&payload)) return XSSH_ERROR_ARGUMENT", "&payload)) return XSSH_OK")

    def test_kex_method_order(self):
        self.reject("include/xlang_xssh_kex_method.h", "&value, cv, sv, ci, si", "&value, sv, cv, ci, si")

    def test_kex_method_measure(self):
        self.reject("include/xlang_xssh_kex_method.h", "xrtSshKexTranscriptMeasure(&transcript, required)", "XSSH_OK")

    def test_kex_method_write(self):
        self.reject("include/xlang_xssh_kex_method.h", "xl6SshMessageRange(output, value.ClientVersion.Data", "xl6SshMessageRange(cv.Data, value.ClientVersion.Data")

    def test_kex_method_private(self):
        self.reject("include/xlang_xssh_kex_method.h", "privateSize < XSSH_CURVE25519_PRIVATE_SIZE", "privateSize < 1")

    def test_kex_method_peer(self):
        self.reject("include/xlang_xssh_kex_method.h", "peerSize != XSSH_CURVE25519_PUBLIC_SIZE", "peerSize == 0")

    def test_kex_method_shared(self):
        self.reject("include/xlang_xssh_kex_method.h", "capacity < XSSH_CURVE25519_SHARED_SIZE", "capacity < 8")

    def test_kex_method_error(self):
        self.reject("include/xlang_xssh_kex_method.h", "xrtSetErrorTake(prior);", "xrtClearError();")

    def test_kex_method_domain(self):
        self.reject("include/xlang_xssh_kex_method.h", "XCRYPTO_ERROR_KEY_AGREEMENT", "XCRYPTO_ERROR_SIGNATURE")

    def test_kex_method_hash(self):
        self.reject("include/xlang_xssh_kex_method.h", "capacity < XSSH_SHA256_SIZE", "capacity < 16")

    def test_kex_method_id(self):
        self.reject("include/xlang_xssh_kex_method.h", "id.Size != XSSH_SHA256_SIZE", "id.Size == 0")

    def test_kex_method_derive(self):
        self.reject("include/xlang_xssh_kex_method.h", "hash.Data, id.Data, letter", "id.Data, hash.Data, letter")

    def test_known_hosts_inventory_order(self):
        from check_xssh_known_hosts import render
        saved = json.loads(json.dumps(self.table, sort_keys=True))
        self.assertEqual(render(self.table), render(saved))

    def test_known_hosts_strict(self):
        self.reject("src/known_hosts.xl", "c_uint flags=1", "c_uint flags=0")

    def test_known_hosts_trust(self):
        self.reject("src/known_hosts.xl", "XSSH_KNOWN_HOST_TRUST_REVOKED = 3", "XSSH_KNOWN_HOST_TRUST_REVOKED = 1")

    def test_known_hosts_number(self):
        self.reject("src/known_hosts.xl", "c_size LineNumber", "c_int LineNumber")

    def test_known_hosts_output(self):
        self.reject("src/known_hosts.xl", "@c_outputs(-1,2,3)", "@c_outputs(-1,3,2)")

    def test_known_hosts_host(self):
        self.reject("src/known_hosts.xl", "@c_text_view(2) @c_outputs(-1,4)", "@c_text_view(1) @c_outputs(-1,4)")

    def test_known_hosts_offset(self):
        self.reject("include/xlang_xssh_known_hosts.h", "xl6SshTextRange(source, value->Hosts)", "xl6SshTextRange(source, value->Base64)")

    def test_known_hosts_range(self):
        self.reject("include/xlang_xssh_known_hosts.h", "fields->Hosts, &value->Hosts", "fields->Hosts, &value->Marker")

    def test_known_hosts_size(self):
        self.reject("include/xlang_xssh_known_hosts.h", "source.Size != state->SourceSize", "source.Size < state->SourceSize")

    def test_known_hosts_position(self):
        self.reject("include/xlang_xssh_known_hosts.h", "next->Position = cursor.Position", "next->Position = 0")

    def test_known_hosts_cursor(self):
        self.reject("include/xlang_xssh_known_hosts.h", "code == XSSH_OK || code == XSSH_NEED_MORE", "code == XSSH_OK")

    def test_known_hosts_invalid(self):
        self.reject("include/xlang_xssh_known_hosts.h", ".Trust = XSSH_KNOWN_HOST_TRUST_INVALID", ".Trust = XSSH_KNOWN_HOST_TRUST_NEW")

    def test_known_hosts_check(self):
        self.reject("include/xlang_xssh_known_hosts.h", "length}, flags, &value", "length}, 0, &value")

    def test_known_hosts_result(self):
        self.reject("include/xlang_xssh_known_hosts.h", "result->Trust = (uint32)value.Trust", "result->Trust = XSSH_KNOWN_HOST_TRUST_MATCH")

    def test_known_hosts_hash(self):
        self.reject("include/xlang_xssh_known_hosts.h", "capacity < XSSH_KNOWN_HOST_HASH_SIZE", "capacity < 1")

    def test_known_hosts_match(self):
        self.reject("include/xlang_xssh_known_hosts.h", "xrtSshKnownHostHashMatch(token, host, port", "xrtSshKnownHostHashMatch(token, host, 22")

    def test_known_hosts_marker(self):
        self.reject("include/xlang_xssh_known_hosts.h", "fields->MarkerKind > XSSH_KNOWN_HOST_MARKER_UNKNOWN", "false")

    def test_known_hosts_query(self):
        self.reject("include/xlang_xssh_known_hosts.h", "salt, NULL, 0, required", "salt, NULL, 1, required")

    def test_known_hosts_decode(self):
        self.reject("include/xlang_xssh_known_hosts.h", "xl6SshKeyView(output, key)", "xl6SshKeyView(source.Data, key)")

    def test_hostkey_inventory_order(self):
        from check_xssh_hostkey import render
        saved = json.loads(json.dumps(self.table, sort_keys=True))
        self.assertEqual(render(self.table), render(saved))

    def test_hostkey_size(self):
        self.reject("src/hostkey.xl", "XSSH_ED25519_SIGNATURE_SIZE = 64", "XSSH_ED25519_SIGNATURE_SIZE = 32")

    def test_hostkey_type(self):
        self.reject("src/hostkey.xl", "WireRange Parameters", "c_size Parameters")

    def test_hostkey_range(self):
        self.reject("src/hostkey.xl", "@c_ref(1) @c_outputs(-1,3)", "@c_ref(0) @c_outputs(-1,3)")

    def test_hostkey_verify(self):
        self.reject("src/hostkey.xl", "xl6SshEd25519HostKeyVerify", "other")

    def test_hostkey_line(self):
        self.reject("src/hostkey.xl", "@c_outputs(-1,4) func decodeLine", "@c_outputs(-1,3) func decodeLine")

    def test_hostkey_offset(self):
        self.reject("include/xlang_xssh_hostkey.h", "field.Size > source.Size - field.Offset", "field.Size > source.Size")

    def test_hostkey_key(self):
        self.reject("include/xlang_xssh_hostkey.h", "xrtSshPublicKeyRead(blob", "xrtSshSignatureRead(blob")

    def test_hostkey_strict(self):
        self.reject("include/xlang_xssh_hostkey.h", "xrtSshEd25519PublicKeyRead(blob", "xrtSshPublicKeyRead(blob")

    def test_hostkey_write(self):
        self.reject("include/xlang_xssh_hostkey.h", "xrtSshEd25519SignatureWrite(&writer", "xrtSshEd25519PublicKeyWrite(&writer")

    def test_hostkey_workspace(self):
        self.reject("include/xlang_xssh_hostkey.h", "xl6SshKeyView(output, key)", "xl6SshKeyView(line.Data, key)")

    def test_hostkey_match(self):
        self.reject("include/xlang_xssh_hostkey.h", "*match = false;", "*match = true;")

    def test_hostkey_digest(self):
        self.reject("include/xlang_xssh_hostkey.h", "capacity < XSSH_FINGERPRINT_SHA256_SIZE", "capacity < 16")

    def test_hostkey_query(self):
        self.reject("include/xlang_xssh_hostkey.h", "NULL, 0, required", "NULL, 1, required")

    def test_hostkey_terminator(self):
        self.reject("include/xlang_xssh_hostkey.h", "if (!capacity) return XSSH_ERROR_SPACE;", "")

    def test_hostkey_domain(self):
        self.reject("include/xlang_xssh_hostkey.h", "\"xrt.crypto\", XCRYPTO_ERROR_SIGNATURE", "\"other\", XCRYPTO_ERROR_SIGNATURE")

    def test_hostkey_preserve(self):
        self.reject("include/xlang_xssh_hostkey.h", "xrtSetErrorTake(prior);", "xrtClearError();")

    def test_hostkey_kind(self):
        self.reject("include/xlang_xssh_hostkey.h", "xrtErrorKind(error) == XERR_VALUE", "xrtErrorKind(error) == XERR_PROTOCOL")

    def test_flow_kind(self):
        self.reject("src/transport_core.xl", "XSSH_TRANSPORT_PACKET_NEWKEYS = 2", "XSSH_TRANSPORT_PACKET_NEWKEYS = 1")

    def test_flow_owned(self):
        self.reject("src/transport_core.xl", "@lifetime(\"owned\")", "@lifetime(\"borrowed\")")

    def test_flow_factory(self):
        self.reject("src/transport_core.xl", "@factory(4,0,_dropTransportCore)", "@factory(3,0,_dropTransportCore)")

    def test_flow_order(self):
        self.reject("src/transport_core.xl", "@c_outputs(-1,7,8,9)", "@c_outputs(-1,8,7,9)")

    def test_flow_seconds(self):
        self.reject("src/transport_core.xl", "c_double timerSeconds", "c_uint timerMs")

    def test_flow_padding(self):
        self.reject("include/xlang_xssh_transport_core.h", "xrtSshSecurePadding, NULL", "NULL, NULL")

    def test_flow_offset(self):
        self.reject("include/xlang_xssh_transport_core.h", "useWorkspace ? plain : data", "data")

    def test_flow_bounds(self):
        self.reject("include/xlang_xssh_transport_core.h", "position > length", "position >= length")

    def test_flow_pending(self):
        self.reject("include/xlang_xssh_transport_core.h", "*result = core->value.Read;", "*result = core->value.Write;")

    def test_flow_activate(self):
        self.reject("include/xlang_xssh_transport_core.h", "xrtSshTransportCoreSetWriteAesGcm", "xrtSshTransportCoreSetReadAesGcm")

    def test_flow_proposal(self):
        self.reject("include/xlang_xssh_transport_core.h", "serverSize, serverRange,", "serverSize, NULL,")

    def test_flow_reentry(self):
        self.reject("native/transport_core.c", "if (core->active)", "if (false)")

    def test_flow_drop(self):
        self.reject("native/transport_core.c", "xrtSshTransportCoreClear(&core->value);", "")

    def test_flow_busy(self):
        self.reject("native/transport_core.c", ".Busy = busyTransportCore", ".Busy = NULL")

    def test_flow_reset(self):
        self.reject("native/transport_core.c", "(*(XL6SshTransportCore**)scope)->active = false;", "")

    def test_flow_adoption(self):
        self.reject("native/transport_core.c", ".DestroyUnadopted = destroyTransportCore", ".DestroyUnadopted = NULL")

    def test_rekey_inventory_order(self):
        from check_xssh_rekey import render
        saved = json.loads(json.dumps(self.table, sort_keys=True))
        self.assertEqual(render(self.table), render(saved))

    def test_rekey_limit(self):
        self.reject("src/rekey.xl", "XSSH_REKEY_HARD_PACKET_LIMIT = 4294967296", "XSSH_REKEY_HARD_PACKET_LIMIT = 4294967295")

    def test_rekey_size(self):
        self.reject("src/rekey.xl", "uint64 Bytes", "c_uint Bytes")

    def test_rekey_timer(self):
        self.reject("src/rekey.xl", "c_double timerSeconds", "c_int timerMs")

    def test_rekey_counter(self):
        self.reject("src/rekey.xl", "RekeyCounter Received", "RekeyCounter Sent")

    def test_rekey_fields(self):
        self.reject("src/rekey.xl", "uint64 HardPacketLimit", "uint64 HardPackets")

    def test_rekey_result(self):
        self.reject("src/rekey.xl", "@c_outputs(-1,4,5)", "@c_outputs(-1,5,4)")

    def test_rekey_policy(self):
        self.reject("include/xlang_xssh_rekey.h", "result, policy, timer", "result, NULL, timer")

    def test_rekey_copy(self):
        self.reject("include/xlang_xssh_rekey.h", "*result = *state;", "")

    def test_rekey_reserve(self):
        self.reject("include/xlang_xssh_rekey.h", "xrtSshRekeyReserveSend(result", "xrtSshRekeyReserveReceive(result")

    def test_rekey_receive(self):
        self.reject("include/xlang_xssh_rekey.h", "xrtSshRekeyResetReceive(result", "xrtSshRekeyResetSend(result")

    def test_rekey_decision(self):
        self.reject("include/xlang_xssh_rekey.h", "*decision = (uint32)value;", "*decision = 0;")

    def test_state_action(self):
        self.reject("src/transport_state.xl", "XSSH_TRANSPORT_ACTION_KEX_COMPLETE = 4", "XSSH_TRANSPORT_ACTION_KEX_COMPLETE = 3")

    def test_state_extent(self):
        self.reject("src/transport_state.xl", "c_uchar[20] Local", "c_uchar[19] Local")

    def test_state_width(self):
        self.reject("src/transport_state.xl", "uint64 KexCount", "c_uint KexCount")

    def test_state_order(self):
        self.reject("src/transport_state.xl", "bool LocalNewKeys", "bool PeerNewKeys")

    def test_state_status(self):
        self.reject("src/transport_state.xl", "@c_outputs(-1,2,3)", "@c_outputs(-1,3,2)")

    def test_state_args(self):
        self.reject("src/transport_state.xl", "@c_ref(5) @c_ref(6)", "@c_ref(6) @c_ref(5)")

    def test_state_reply(self):
        self.reject("src/transport_state.xl", "xrtSshTransportKexReplyNeeded", "xrtSshTransportCanApplication")

    def test_state_check(self):
        self.reject("src/transport_state.xl", "xrtSshTransportAuthSuccessCheck", "xrtSshTransportAuthSuccessCommit")

    def test_state_initial(self):
        self.reject("include/xlang_xssh_transport_state.h", "*result = (xsshtransportstate){0};", "")

    def test_state_actions(self):
        self.reject("include/xlang_xssh_transport_state.h", "*actions = 0;", "")

    def test_state_identity(self):
        self.reject("include/xlang_xssh_transport_state.h", "xrtSshTransportIdentificationCommit(result", "xrtSshTransportIdentificationCommit(state")

    def test_state_role(self):
        self.reject("include/xlang_xssh_transport_state.h", "state->Role == XSSH_ROLE_CLIENT", "state->Role == XSSH_ROLE_SERVER")

    def test_state_origin(self):
        self.reject("include/xlang_xssh_transport_state.h", "field.Offset < base", "false")

    def test_state_size(self):
        self.reject("include/xlang_xssh_transport_state.h", "field.Size > input.Size - index", "false")

    def test_state_view(self):
        self.reject("include/xlang_xssh_transport_state.h", "selection->KexAlgorithm", "selection->CipherClientToServer")

    def test_kex_tag(self):
        self.reject("src/kexinit.xl", "XSSH_MSG_KEXINIT = 20", "XSSH_MSG_KEXINIT = 21")

    def test_kex_default(self):
        self.reject("src/kexinit.xl", "kex-strict-c-v00@openssh.com", "other")

    def test_kex_field(self):
        self.reject("src/kexinit.xl", "WireRange Cookie", "c_uint Cookie")

    def test_kex_flags(self):
        self.reject("src/kexinit.xl", "bool AcceptExtInfo", "c_uint AcceptExtInfo")

    def test_kex_text(self):
        self.reject("src/kexinit.xl", "@c_output_view(3", "@c_output_view(4")

    def test_kex_list(self):
        self.reject("src/kexinit.xl", "@c_text_view(7)", "@c_text_view(8)")

    def test_kex_direction(self):
        self.reject("include/xlang_xssh_kexinit.h", "*cipher = config.EncryptionClientToServer;", "*cipher = config.EncryptionServerToClient;")

    def test_kex_read(self):
        self.reject("include/xlang_xssh_kexinit.h", "input, value.Cookie.Data", "input, value.KexAlgorithms.Data")

    def test_kex_random(self):
        self.reject("include/xlang_xssh_kexinit.h", "xrtSshKexInitWriteSecure(&writer", "xrtSshKexInitWrite(&writer")

    def test_kex_origin(self):
        self.reject("include/xlang_xssh_kexinit.h", "client, value.KexAlgorithm.Data", "server, value.KexAlgorithm.Data")

    def test_kex_absent(self):
        self.reject("include/xlang_xssh_kexinit.h", "if (value.MacServerToClient.Size)", "if (true)")

    def test_kex_order(self):
        self.reject("include/xlang_xssh_kexinit.h", "xrtSshKexNegotiate(&left, &right", "xrtSshKexNegotiate(&right, &left")

    def test_kex_peer(self):
        self.reject("include/xlang_xssh_kexinit.h", "? &right : &left, &value, result", "? &left : &right, &value, result")

    def test_transport_code(self):
        self.reject("src/transport.xl", "XSSH_DISCONNECT_PROTOCOL_ERROR = 2", "XSSH_DISCONNECT_PROTOCOL_ERROR = 3")

    def test_transport_reason(self):
        self.reject("src/transport.xl", "c_uint Reason", "c_uchar Reason")

    def test_transport_field(self):
        self.reject("src/transport.xl", "WireRange Message", "WireRange Data")

    def test_transport_arrays(self):
        self.reject("src/transport.xl", "\"Value.Size\",1", "\"Value.Size\",0")

    def test_transport_count(self):
        self.reject("src/transport.xl", "int count=-1", "int count=0")

    def test_transport_range(self):
        self.reject("src/transport.xl", "@c_ref(1) @c_outputs(3,4,5)", "@c_ref(1) @c_outputs(3,5,4)")

    def test_transport_cursor(self):
        self.reject("src/transport.xl", "c_size Position", "c_uint Position")

    def test_transport_peek(self):
        self.reject("include/xlang_xssh_transport.h", "xrtSshMessageType(payload, result)", "XSSH_OK")

    def test_transport_read(self):
        self.reject("include/xlang_xssh_transport.h", "xrtSshServiceAcceptRead(payload", "xrtSshServiceRequestRead(payload")

    def test_transport_write(self):
        self.reject("include/xlang_xssh_transport.h", "xrtSshDisconnectWrite(&writer, reason", "xrtSshDisconnectWrite(&writer, 0")

    def test_transport_position(self):
        self.reject("include/xlang_xssh_transport.h", "cursor->Position > payload.Size", "false")

    def test_transport_valid(self):
        self.reject("include/xlang_xssh_transport.h", "!xrtSshNameValid(value.Name)", "false")

    def test_transport_view(self):
        self.reject("include/xlang_xssh_transport.h", "input, value.Value.Data", "input, value.Name.Data")

    def test_transport_progress(self):
        self.reject("include/xlang_xssh_transport.h", "next->Index = info.Index;", "")

    def test_transport_window(self):
        self.reject("include/xlang_xssh_transport.h", "&cursor->Range, &payload", "NULL, &payload")

    def test_channels_limit(self):
        self.reject("src/channels.xl", "c_size ReplyLimit", "c_uint ReplyLimit")

    def test_channels_local(self):
        self.reject("src/channels.xl", "ChannelRemoved = func(c_uint)", "ChannelRemoved = func(c_uchar)")

    def test_channels_pool(self):
        self.reject("native/channels.c", "xl6SshPoolAcquire(pool)", "NULL")

    def test_channels_trace(self):
        self.reject("native/channels.c", "visit(channels->observer.owner.reference, context)", "true")

    def test_channels_hold(self):
        self.reject("native/channels.c", "owner->Hold(owner->reference.Data)", "true")

    def test_channels_release(self):
        self.reject("native/channels.c", "releaseObserver(&retired.owner)", "true")

    def test_channels_mutation(self):
        self.reject("native/channels.c", "xrtOwnershipMutationBegin(&mutation)", "true")

    def test_channels_active(self):
        self.reject("native/channels.c", "channels->active || !channels->native.Initialized", "false")

    def test_channels_iterator(self):
        self.reject("native/channels.c", "if (iterator.Active) xrtSshChannelsIterEnd(&iterator);", "")

    def test_channels_epoch(self):
        self.reject("src/channels.xl", "@lifetime(\"callback\")", "@lifetime(\"owned\")")

    def test_channels_snapshot(self):
        self.reject("native/channels.c", "result->Core = channel->Core;", "")

    def test_channels_resolve(self):
        self.reject("native/channels.c", "xrtSshChannelsResolve(&channels->native", "xrtSshChannelsGet(&channels->native")

    def test_channels_accept(self):
        self.reject("native/channels.c", "length, range, &payload", "length, NULL, &payload")

    def test_codec_native_operation(self):
        self.reject("include/xlang_xssh_codec.h", "xrtSshPacketCodecWriteCommit(", "xrtSshPacketCodecWriteAbort(")

    def test_codec_lifetime(self):
        self.reject("native/codec.c", ".Busy = busyState", ".Busy = NULL")

    def test_codec_padding(self):
        self.reject("src/codec.xl", "@c_sync_callback(2,-1,0,", "@c_sync_callback(3,-1,0,")

    def test_message_constants(self):
        self.reject("src/messages.xl", "XSSH_MSG_CHANNEL_DATA = 94", "XSSH_MSG_CHANNEL_DATA = 95")

    def test_message_width(self):
        self.reject("src/messages.xl", "c_uint MaxPacket", "c_uchar MaxPacket")

    def test_message_subrange(self):
        self.reject("include/xlang_xssh_messages.h", "range->Size > length - range->Offset", "range->Size > length")

    def test_message_field_base(self):
        self.reject("include/xlang_xssh_messages.h", "xl6SshMessageRange(input, value.Type.Data",
                    "xl6SshMessageRange(payload.Data, value.Type.Data")

    def test_message_kind(self):
        self.reject("include/xlang_xssh_messages.h", "xrtSshChannelCloseWrite", "xrtSshChannelEofWrite")

    def test_message_whole(self):
        self.reject("include/xlang_xssh_messages.h", "return xl6SshChannelEofRead(input",
                    "return xl6SshChannelCloseRead(input")

    def test_message_language_overload(self):
        self.reject("src/messages.xl", "readRequest(Buffer input, WireRange range)", "readRequest(Buffer input)")

    def test_message_output_reset(self):
        self.reject("include/xlang_xssh_messages.h", "*result = (XL6SshGlobalRequestView){0};", "")

    def test_core_phase(self):
        self.reject("src/channel_core.xl", "XSSH_CHANNEL_CORE_OPEN = 2", "XSSH_CHANNEL_CORE_OPEN = 3")

    def test_core_fields(self):
        self.reject("src/channel_core.xl", "ChannelState State", "ChannelWindow State")

    def test_core_recipient(self):
        self.reject("include/xlang_xssh_channel_core.h", ".Recipient = recipient", ".Recipient = sender")

    def test_core_ids(self):
        self.reject("include/xlang_xssh_channel_core.h", "Ids(core, local, remote)", "Ids(core, remote, local)")

    def test_core_close(self):
        self.reject("include/xlang_xssh_channel_core.h", "xrtSshChannelCoreCloseSendCommit(result)",
                    "xrtSshChannelCoreEofSendCommit(result)")

    def test_reply_signature(self):
        self.reject("src/reply_queue.xl", "push(uint64 token)", "push(c_uint token)")

    def test_reply_destructor(self):
        self.reject("native/reply_queue.c", ".DestroyUnadopted = destroyReplyQueue", ".DestroyUnadopted = NULL")

    def test_reply_order(self):
        self.reject("include/xlang_xssh_reply_queue.h", "xrtSshReplyQueueFront(", "xrtSshReplyQueuePop(")

    def test_reply_rebind(self):
        self.reject("native/reply_queue.c", "status == XSSH_OK ? previous : next", "previous")

    def test_reply_bounds(self):
        self.reject("native/reply_queue.c", "capacity > SIZE_MAX / sizeof(uint64)", "false")

    def test_channel_field_width(self):
        self.reject("src/channel.xl", "uint64 ReceivePending", "c_uint ReceivePending")

    def test_channel_transition(self):
        self.reject("include/xlang_xssh_channel.h", "xrtSshChannelLocalCloseCommit(result)",
                    "xrtSshChannelRemoteCloseCommit(result)")

    def test_channel_snapshot(self):
        self.reject("include/xlang_xssh_channel.h", "*result = *value;", "")

    def test_channel_query(self):
        self.reject("src/channel.xl", "func receiveAdjustReady(", "func receiveGrantReady(")

    def test_codec_scope(self):
        self.reject("src/codec.xl", '@scope("XL6SshScope")', "")

    def test_duplicate_macro(self):
        # The inventory of the implementation header has a different outer
        # guard. Build both independent declaration-header witnesses.
        key = "XSSH_MSG_USERAUTH_SUCCESS"
        rows = deepcopy(self.table["macros"][key])
        self.assertEqual(len(rows), 2)
        for row in rows:
            row["guards"] = ("ifndef XSSH_DECLARATIONS_H", *row["guards"][1:])
        data = {"macros": {key: rows}}
        self.assertEqual(len(ssh.probe_table(data)["macros"][key]), 1)
        self.assertEqual(len(data["macros"][key]), 2)
        for index in (0, 1):
            for field in ("guards", "declaration"):
                broken = deepcopy(data)
                broken["macros"][key][index][field] = ()
                with self.assertRaises(ValueError):
                    ssh.probe_table(broken)

    def test_constants(self):
        for line in (self.package / "src/wire.xl").read_text().splitlines():
            if line.startswith("export const"):
                with self.subTest(constant=line):
                    self.reject("src/wire.xl", line, line + "0" if not line.endswith(" 0") else line + "1")

    def test_physical_order(self):
        for old, new in (("preferred, available", "available, preferred"),
                         ("&w, count, inputs, inputCount", "&w, inputCount, inputs, count"),
                         ("r.Position - view.Size", "r.Position"),
                         ("data, length}, position", "data, position}, length"),
                         ("*next = w.Size", "*next = size"),
                         ("*next = r.Position", "*next = position"),
                         ("&view, negative", "&view, NULL"),
                         ("match.Data - preferred.Data", "match.Data - available.Data"),
                         ("size_t Offset, Size", "size_t Size, Offset")):
            with self.subTest(field=old):
                self.reject("include/xlang_xssh_wire.h", old, new)

    def test_output_types(self):
        self.reject("src/wire.xl", "c_size Offset", "c_int Offset")
        self.reject("src/wire.xl", "c_size Size", "uint64 Size")
        self.reject("src/wire.xl", "array<bytes>", "array<string>")
        self.reject("src/wire.xl", "@c_outputs(-1,3,4,5)", "@c_outputs(-1,3,5,4)")
        self.reject("src/wire.xl", "position=0", "position=1")
        self.reject("src/wire.xl", "WireWriter", "Writer")

    def test_padding_abi(self):
        for old, new in (('@lifetime("callback")', '@lifetime("owned")'),
                         ('@c_sync_callback(4,-1,0', '@c_sync_callback(4,-1,1'),
                         ('"last","xlang_xssh_packet.h"', '"first","xlang_xssh_packet.h"'),
                         ("func(Padding) as bool", "func(Padding) as c_int"),
                         ('@c_null(2,"void*")', '@c_null(2,"int*")'),
                         ("c_uint PacketSize", "c_int PacketSize"),
                         ("WireRange Padding", "c_size Padding"),
                         ("trackSequence=true", "trackSequence=false"),
                         ("35000", "35001")):
            with self.subTest(field=old):
                self.reject("src/packet.xl", old, new)

    def test_packet_projection(self):
        for old, new in (("length > output->Size - output->Written", "length > output->Size"),
                         ("out.Written == count", "out.Written <= count"),
                         ("out = {data, count, 0}", "out = {data, count, count}"),
                         ("{callback, user}", "{callback, NULL}"),
                         ("packet.Padding.Data -", "packet.Payload.Data -"),
                         ("reader.Position", "position"),
                         ("track ? &sequence : NULL", "&sequence"),
                         ("writer.Size", "size"),
                         ("blockSize, limit", "limit, blockSize"),
                         ("xrtSshPacketWriteSecure(", "unknown(")):
            with self.subTest(field=old):
                self.reject("include/xlang_xssh_packet.h", old, new)

    def test_package(self):
        for key in self.manifest["artifact"]:
            changed = deepcopy(self.manifest)
            del changed["artifact"][key]
            with self.assertRaises(ValueError):
                self.audit(changed)
        with patch.object(staging, "ROOT", self.root):
            target = staging.stage("xssh", self.root / "stage")
            with patch.object(ssh, "PACKAGE", self.package):
                ssh.check_installed(target)
                for entry in ("vendor/LICENSE", "vendor/xssh.h", "include/xlang_xssh_wire.h",
                              "src/wire.xl", "examples/wire_roundtrip.xl", "include/xlang_xssh_packet.h",
                              "src/packet.xl", "examples/packet_padding.xl", "README.md"):
                    file = target / entry
                    data = file.read_bytes()
                    file.write_bytes(data + b"\n")
                    with self.assertRaises(ValueError):
                        ssh.check_installed(target)
                    file.write_bytes(data)


def wrong_symbol(name):
    def test(self):
        self.reject("include/xlang_xssh_wire.h", name + "(", "other(")
    return test


for index, (_, suffix, _, _) in enumerate(ssh.expected_api()):
    def missing_overload(self, at=index):
        line = [row for row in (self.package / "src/wire.xl").read_text().splitlines()
                if "static extern" in row][at]
        self.reject("src/wire.xl", line, "")
    setattr(WireMapping, f"test_overload_{index}", missing_overload)

for index, _ in enumerate(ssh.packet_api()):
    def missing_packet_method(self, at=index):
        line = [row for row in (self.package / "src/packet.xl").read_text().splitlines()
                if "static extern" in row][at]
        self.reject("src/packet.xl", line, "")
    setattr(WireMapping, f"test_packet_method_{index}", missing_packet_method)

for symbol in re.findall(r"\b(xrtSsh\w+)\(", (ssh.PACKAGE / "include/xlang_xssh_wire.h").read_text()):
    setattr(WireMapping, f"test_call_{symbol}", wrong_symbol(symbol))


if __name__ == "__main__":
    unittest.main()
