"""Guard the Rudp binding surface independently of execution or a release tree."""

import json
from pathlib import Path
import shutil
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

import stage_xrt_source_package as staging
import check_xrudp as rudp
from inventory_xrt_extlibs import inventory


class RudpMappingTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        body = (rudp.PACKAGE / "vendor/xrudp.h").read_text(encoding="utf8")
        cls.table = inventory(body.split("#if defined(XRUDP_IMPLEMENTATION) && !defined(XRUDP_IMPLEMENTATION_ONCE)")[0])

    def setUp(self):
        folder = TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.package = Path(folder.name) / "xrudp"
        shutil.copytree(rudp.PACKAGE, self.package)
        self.manifest = json.loads((self.package / "xlang.package.json").read_bytes())

    def audit(self):
        with patch.object(rudp, "PACKAGE", self.package):
            return rudp.language_mapping(self.table, self.manifest)

    def reject(self, file, before, after):
        path = self.package / file
        text = path.read_text(encoding="utf8")
        self.assertIn(before, text)
        path.write_text(text.replace(before, after, 1), encoding="utf8")
        with self.assertRaises(ValueError):
            self.audit()

    def test_profile(self):
        mapping, constants, fields = self.audit()
        self.assertEqual(len(mapping), 140)
        self.assertEqual(len(constants), 119)
        self.assertEqual(sum(map(len, fields.values())), 272)
        self.assertEqual(mapping["xrtRudpDatagramSent"], "Datagrams.sent")

    def test_broader_sources_need_review(self):
        self.manifest["artifact"]["cSources"].append("native/second.c")
        with self.assertRaises(ValueError):
            self.audit()

    def test_both_license_sources_survive_staging(self):
        # Use a real binding root for staging, separate from the target.
        with TemporaryDirectory() as tmp:
            root = Path(tmp)
            shutil.copytree(self.package, root / "lib/bindings/xrudp")
            with patch.object(staging, "ROOT", root):
                staged = staging.stage("xrudp", root / "extlibs")
                notices = json.loads((staged / "upstream.json").read_bytes())["licenses"]
                self.assertEqual({entry["path"] for entry in notices}, {"LICENSE", "extlibs/xrudp/LICENSE"})
                self.assertEqual({entry["sha256"] for entry in notices}, {staging.sha256(staged / "vendor/LICENSE")})

    def test_conflicting_licenses(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp)
            shutil.copytree(self.package, root / "lib/bindings/xrudp")
            lock = json.loads(staging.BASELINE.read_bytes())
            lock["products"]["xrudp"]["licenses"][0]["sha256"] = "0" * 64
            baseline = root / "upstream.json"
            baseline.write_text(json.dumps(lock), encoding="utf8")
            with patch.object(staging, "ROOT", root), patch.object(staging, "BASELINE", baseline):
                with self.assertRaisesRegex(ValueError, "pinned XRT license"):
                    staging.stage("xrudp", root / "extlibs")
            self.assertFalse((root / "extlibs/xrudp").exists())


# Exercise every class, record projection, lifetime and physical argument check.
MUTATIONS = {
    "handshake_ParametersDefault": ("src/handshake.xl", "xrtRudpParametersDefault"),
    "handshake_ParametersEncode": ("src/handshake.xl", "xrtRudpParametersEncode"),
    "handshake_ParametersDecode": ("include/xlang_xrudp_handshake.h", "xrtRudpParametersDecode(input, size, output)"),
    "handshake_HandshakeAllocationSize": ("src/handshake.xl", "xrtRudpHandshakeAllocationSize"),
    "handshake_HandshakeCreate": ("include/xlang_xrudp_handshake.h", "xrtRudpHandshakeCreate(&native, now, &owner->Native)"),
    "handshake_HandshakeRetry": ("include/xlang_xrudp_handshake.h", "xrtRudpHandshakeRetry(key, scope, local, source, now, hello, size, output, capacity, written)"),
    "handshake_HandshakeAccept": ("include/xlang_xrudp_handshake.h", "xrtRudpHandshakeAccept(&native, key, NULL, source, now, packet, size, &owner->Native)"),
    "handshake_HandshakeInput": ("include/xlang_xrudp_handshake.h", "xrtRudpHandshakeInput(owner->Native, packet, size, now)"),
    "handshake_HandshakeNext": ("include/xlang_xrudp_handshake.h", "xrtRudpHandshakeNext(owner->Native, now, output, capacity, written, due)"),
    "handshake_HandshakeInfo": ("include/xlang_xrudp_handshake.h", "xrtRudpHandshakeInfo(owner->Native, info)"),
    "handshake_HandshakeTakeCipher": ("include/xlang_xrudp_handshake.h", "xrtRudpHandshakeTakeCipher(owner->Native, output)"),
    "handshake_HandshakeDestroy": ("native/handshake.c", "xrtRudpHandshakeDestroy(owner->Native)"),
    "handshake_timeout": ("src/handshake.xl", "uint64 XRUDP_HANDSHAKE_MAX_TIMEOUT_US"),
    "handshake_defaultUs": ("src/handshake.xl", "uint64 XRUDP_HANDSHAKE_DEFAULT_TIMEOUT_US"),
    "handshake_phase": ("src/handshake.xl", "c_uint XRUDP_HANDSHAKE_ESTABLISHED"),
    "handshake_parameterType": ("src/handshake.xl", "c_uint MaxMessageSize"),
    "handshake_credit": ("src/handshake.xl", "uint64 ConnectionCredit"),
    "handshake_peer": ("src/handshake.xl", "c_uchar[32] PeerPublic"),
    "handshake_binding": ("src/handshake.xl", "bool BindContext"),
    "handshake_scope": ("src/handshake.xl", "c_uchar[16] Scope"),
    "handshake_state": ("src/handshake.xl", "Parameters PeerParameters"),
    "handshake_callback": ("src/handshake.xl", "@c_owned_callback(0,-1"),
    "handshake_callbackSpan": ("src/handshake.xl", "@c_callback_span(0,0"),
    "handshake_transfer": ("src/handshake.xl", "@factory(1,0,_destroyCipher)"),
    "handshake_due": ("src/handshake.xl", "@c_outputs(-1,4,5)"),
    "handshake_previous": ("src/handshake.xl", "Buffer previous, Address source"),
    "handshake_trust": ("src/handshake.xl", "func acceptByTrust("),
    "handshake_role": ("src/handshake.xl", "c_uint Role"),
    "handshake_nativeInfo": ("src/handshake.xl", "c_uint Failure"),
    "handshake_owner": ("src/handshake.xl", "@scope(\"XL6RudpNoiseScope\")"),
    "handshake_policy": ("src/handshake.xl", "@policy(\"xl6RudpHandshakePolicy\")"),
    "handshake_stage": ("src/handshake.xl", "func start(HandshakeConfig"),
    "handshake_hello": ("src/handshake.xl", "bytes hello"),
    "handshake_write": ("src/handshake.xl", "func parametersEncode"),
    "handshake_drop": ("native/handshake.c", "owner->Trust.Owner.Drop(owner->Trust.Owner.reference.Data)"),
    "handshake_hold": ("native/handshake.c", "if (!callback->Hold(callback->reference.Data))"),
    "handshake_guard": ("native/handshake.c", ".CallBegin = xl6RudpBeginCall"),
    "handshake_close": ("native/handshake.c", ".RequestClose = xl6RudpAllowCall"),
    "handshake_active": ("native/handshake.c", ".flags = XL6_FOREIGN_VIEW_DEFER_ACTIVE_DESTROY"),
    "handshake_ownerData": ("native/handshake.c", "owner->Trust = (XL6RudpTrustRegistration){handler, user, *callback, false}"),
    "handshake_trace": ("native/handshake.c", ".TraceRaw = xl6RudpTraceTrust"),
    "handshake_destroy": ("native/handshake.c", ".Destroy = dropHandshake"),
    "handshake_config": ("include/xlang_xrudp_handshake.h", "secret, local, pin, config->Scope"),
    "handshake_link": ("include/xlang_xrudp_handshake.h", "owner->Trust.Handler ? &owner->Trust"),
    "handshake_context": ("include/xlang_xrudp_handshake.h", "config->BindContext ? config->ApplicationContext"),
    "handshake_authorization": ("include/xlang_xrudp_handshake.h", "owner->Trust.Handler ? xl6RudpAuthorizePeer"),
    "handshake_pin": ("include/xlang_xrudp_handshake.h", "secret, NULL, pin"),
    "handshake_address": ("include/xlang_xrudp_handshake.h", "keySize != XRUDP_KEY_SIZE || localSize"),
    "handshake_key": ("include/xlang_xrudp_handshake.h", "secretSize != XRUDP_KEY_SIZE"),
    "handshake_optional": ("include/xlang_xrudp_handshake.h", "secret, localPublic, NULL"),
    "handshake_both": ("include/xlang_xrudp_handshake.h", "&native, key, previous, source"),
    "handshake_badsize": ("include/xlang_xrudp_handshake.h", "previousSize != XRUDP_KEY_SIZE"),
    "handshake_pinSize": ("include/xlang_xrudp_handshake.h", "localPublicSize != XRUDP_KEY_SIZE"),
    "handshake_wrongPolicy": ("include/xlang_xrudp_handshake.h", "owner->Native || secretSize"),
    "handshake_emptytrust": ("native/noise.c", "!owner->Handler || visit"),
    "noise_NoiseAllocationSize": ("src/noise.xl", "xrtRudpNoiseAllocationSize"),
    "noise_NoiseCreate": ("include/xlang_xrudp_noise.h", "xrtRudpNoiseCreate(&config, output)"),
    "noise_NoiseDestroy": ("native/noise.c", "xrtRudpNoiseDestroy(raw)"),
    "noise_AuthorizedNoiseDestroy": ("native/noise.c", "xrtRudpNoiseDestroy(owner->Native)"),
    "noise_NoiseInfo": ("include/xlang_xrudp_noise.h", "xrtRudpNoiseInfo(noise, output)"),
    "noise_AuthorizedNoiseInfo": ("include/xlang_xrudp_noise.h", "xrtRudpNoiseInfo(noise->Native, output)"),
    "noise_NoiseWrite": ("include/xlang_xrudp_noise.h", "xrtRudpNoiseWrite(noise, input, size, output, capacity, written)"),
    "noise_AuthorizedNoiseWrite": ("include/xlang_xrudp_noise.h", "xrtRudpNoiseWrite(noise->Native, input, size, output, capacity, written)"),
    "noise_NoiseRead": ("src/noise.xl", "xrtRudpNoiseRead"),
    "noise_AuthorizedNoiseRead": ("include/xlang_xrudp_noise.h", "xrtRudpNoiseRead(noise->Native, input, size)"),
    "noise_NoisePeerParameters": ("include/xlang_xrudp_noise.h", "xrtRudpNoisePeerParameters(noise, output, capacity, written)"),
    "noise_AuthorizedNoisePeerParameters": ("include/xlang_xrudp_noise.h", "xrtRudpNoisePeerParameters(noise->Native, output, capacity, written)"),
    "noise_NoiseCreateCipher": ("include/xlang_xrudp_noise.h", "xrtRudpNoiseCreateCipher(noise, local, peer, limit, output)"),
    "noise_AuthorizedNoiseCreateCipher": ("include/xlang_xrudp_noise.h", "xrtRudpNoiseCreateCipher(noise->Native, local, peer, limit, output)"),
    "noise_message": ("src/noise.xl", "c_uint XRUDP_NOISE_MESSAGE_MAX"),
    "noise_role": ("src/noise.xl", "c_uint XRUDP_INITIATOR"),
    "noise_taken": ("src/noise.xl", "bool KeysTaken"),
    "noise_hash": ("src/noise.xl", "c_uchar[32] HandshakeHash"),
    "noise_peer": ("src/noise.xl", "c_uchar[32] PeerPublic"),
    "noise_param": ("src/noise.xl", "c_size PeerParameterSize"),
    "noise_callbackType": ("src/noise.xl", "typedef NoiseTrust = func(NoisePeer)"),
    "noise_peerType": ("src/noise.xl", "\"const xbytesview*\" class NoisePeer"),
    "noise_trustOwner": ("src/noise.xl", "@c_owned_callback(4,-1"),
    "noise_responderSpan": ("src/noise.xl", "@c_callback_span(2,0"),
    "noise_scope": ("src/noise.xl", "@scope(\"XL6RudpNoiseScope\")"),
    "noise_transfer": ("src/noise.xl", "@factory(4,0,_destroyCipher)"),
    "noise_transferId": ("src/noise.xl", "func createCipher(c_uchar[16] localId"),
    "noise_rollback": ("src/noise.xl", "_destroyAuthorizedNoise(AuthorizedNoise owner)"),
    "noise_read": ("src/noise.xl", "func read(bytes message)"),
    "noise_staticKey": ("src/noise.xl", "func publicKey(Buffer secret"),
    "noise_open": ("src/noise.xl", "func open(c_uint role"),
    "noise_withTrust": ("src/noise.xl", "func withTrust(c_uint role"),
    "noise_assign": ("native/noise.c", "config->Trust = xl6RudpAuthorizePeer"),
    "noise_context": ("native/noise.c", "config->TrustContext = &owner->Trust"),
    "noise_handler": ("native/noise.c", "owner->Handler(key, XRUDP_KEY_SIZE"),
    "noise_release": ("native/noise.c", "owner->Trust.Owner.Drop(owner->Trust.Owner.reference.Data)"),
    "noise_trace": ("native/noise.c", "visit(owner->Owner.reference, context)"),
    "noise_hold": ("native/noise.c", "callback->Hold(callback->reference.Data)"),
    "noise_defaultRole": ("native/noise.c", "XRUDP_RESPONDER, secret, NULL"),
    "noise_requestClose": ("native/noise.c", ".RequestClose = xl6RudpAllowCall"),
    "noise_active": ("native/noise.c", "owner->InTrust = true"),
    "noise_pending": ("native/noise.c", ".flags = XL6_FOREIGN_VIEW_DEFER_ACTIVE_DESTROY"),
    "noise_pinSize": ("native/noise.c", "pinSize != XRUDP_KEY_SIZE"),
    "noise_size": ("native/noise.c", "if (size != XRUDP_KEY_SIZE) return"),
    "noise_allocate": ("native/noise.c", "xrtRudpNoiseCreate(config, &owner->Native)"),
    "noise_callbackGuard": ("native/noise.c", "if (!((const XL6RudpTrustRegistration*)raw)->InTrust)"),
    "noise_authorizedDrop": ("native/noise.c", ".Destroy = dropAuthorized"),
    "noise_drop": ("native/noise.c", ".Destroy = dropNoise"),
    "noise_cancel": ("native/noise.c", "if (result != XRUDP_OK) xl6RudpAuthorizedNoiseDestroy(owner)"),
    "noise_publicKey": ("include/xlang_xrudp_noise.h", "xrtX25519Public(secret, output)"),
    "noise_cfg": ("include/xlang_xrudp_noise.h", "(xrudprole)role, secret, pin"),
    "noise_matches": ("include/xlang_xrudp_noise.h", "xrtConstTimeEqual(peer->Data, pin, size)"),
    "noise_pinned": ("include/xlang_xrudp_noise.h", "pinSize != XRUDP_KEY_SIZE"),
    "cipher_CipherAllocationSize": ("src/cipher.xl", "xrtRudpCipherAllocationSize"),
    "cipher_CipherCreate": ("include/xlang_xrudp_cipher.h", "xrtRudpCipherCreate(send, receive, local, peer, limit, output)"),
    "cipher_CipherDestroy": ("native/cipher.c", "xrtRudpCipherDestroy(raw)"),
    "cipher_CipherState": ("include/xlang_xrudp_cipher.h", "xrtRudpCipherState(cipher, state)"),
    "cipher_CipherSeal": ("include/xlang_xrudp_cipher.h", "xrtRudpCipherSeal(cipher, input, size, output, capacity, written)"),
    "cipher_CipherOpen": ("include/xlang_xrudp_cipher.h", "xrtRudpCipherOpen(cipher, input, size, output, capacity, written)"),
    "cipher_CipherInspect": ("include/xlang_xrudp_cipher.h", "xrtRudpCipherInspect(cipher, input, size, output, capacity, written)"),
    "cipher_CipherUpdateKey": ("src/cipher.xl", "xrtRudpCipherUpdateKey"),
    "cipher_CipherRetirePrevious": ("src/cipher.xl", "xrtRudpCipherRetirePrevious"),
    "cipher_CookieCreate": ("include/xlang_xrudp_cipher.h", "xrtRudpCookieCreate(key, scope, hash, address, now, output, capacity)"),
    "cipher_CookieVerify": ("include/xlang_xrudp_cipher.h", "xrtRudpCookieVerify(current, NULL, scope, hash, address, now, age, cookie, size)"),
    "cipher_limit": ("src/cipher.xl", "uint64 XRUDP_KEY_PACKETS_MAX"),
    "cipher_age": ("src/cipher.xl", "uint64 XRUDP_COOKIE_MAX_AGE_US"),
    "cipher_epoch": ("src/cipher.xl", "c_uint PreviousReceiveEpoch"),
    "cipher_counter": ("src/cipher.xl", "uint64 NextPacketNumber"),
    "cipher_confirmation": ("src/cipher.xl", "bool SendKeyPending"),
    "cipher_factory": ("src/cipher.xl", "@factory(7,0,_destroyCipher)"),
    "cipher_ids": ("src/cipher.xl", "c_uchar[16] localId"),
    "cipher_send": ("src/cipher.xl", "func seal(Buffer input"),
    "cipher_input": ("src/cipher.xl", "func open(bytes input"),
    "cipher_inspect": ("src/cipher.xl", "func inspect(Buffer input"),
    "cipher_seal_alias": ("src/cipher.xl", "sealInPlace(Buffer output, c_size offset"),
    "cipher_inspect_alias": ("src/cipher.xl", "inspectInPlace(Buffer output, c_size offset"),
    "cipher_open_alias": ("src/cipher.xl", "openInPlace(Buffer output, c_size offset"),
    "cipher_issue": ("src/cipher.xl", "func issue(Buffer key"),
    "cipher_rotating": ("src/cipher.xl", "func verify(Buffer currentKey, Buffer previousKey"),
    "cipher_hash": ("src/cipher.xl", "func issue(Buffer key, c_uchar[16] scope, c_uchar[32] helloHash"),
    "cipher_send_key": ("include/xlang_xrudp_cipher.h", "sendSize != XRUDP_KEY_SIZE"),
    "cipher_receive_key": ("include/xlang_xrudp_cipher.h", "receiveSize != XRUDP_KEY_SIZE"),
    "cipher_issue_key": ("include/xlang_xrudp_cipher.h", "keySize != XRUDP_KEY_SIZE"),
    "cipher_current": ("include/xlang_xrudp_cipher.h", "if (currentSize != XRUDP_KEY_SIZE) return XRUDP_ARGUMENT"),
    "cipher_previous": ("include/xlang_xrudp_cipher.h", "previousSize != XRUDP_KEY_SIZE"),
    "cipher_rotation": ("include/xlang_xrudp_cipher.h", "current, previous, scope, hash, address, now, age, cookie, size"),
    "cipher_bounds": ("include/xlang_xrudp_cipher.h", "size > capacity - offset"),
    "cipher_seal_offset": ("include/xlang_xrudp_cipher.h", "xrtRudpCipherSeal(cipher, (const unsigned char*)output + offset"),
    "cipher_inspect_offset": ("include/xlang_xrudp_cipher.h", "xrtRudpCipherInspect(cipher, (const unsigned char*)output + offset"),
    "cipher_open_offset": ("include/xlang_xrudp_cipher.h", "xrtRudpCipherOpen(cipher, (const unsigned char*)output + offset"),
    "cipher_close": ("native/cipher.c", ".Destroy = dropCipher"),
    "address_StunDecode": ("include/xlang_xrudp_address.h", "xrtRudpStunDecode(data, size, message)"),
    "address_StunRequest": ("include/xlang_xrudp_address.h", "xrtRudpStunRequest(transaction, fingerprint, output, capacity, written)"),
    "address_StunIndication": ("include/xlang_xrudp_address.h", "xrtRudpStunIndication(transaction, fingerprint, output, capacity, written)"),
    "address_StunResponse": ("include/xlang_xrudp_address.h", "xrtRudpStunResponse(transaction, mapped, fingerprint, output, capacity, written)"),
    "address_StunError": ("include/xlang_xrudp_address.h", "xrtRudpStunError(transaction, code, unknown, count, fingerprint, output, capacity, written)"),
    "address_DiscoveryInit": ("src/address.xl", "xrtRudpDiscoveryInit"),
    "address_DiscoveryNext": ("include/xlang_xrudp_address.h", "xrtRudpDiscoveryNext(job, now, output, capacity, written, next)"),
    "address_DiscoverySent": ("src/address.xl", "xrtRudpDiscoverySent"),
    "address_DiscoveryInput": ("src/address.xl", "xrtRudpDiscoveryInput"),
    "address_DiscoveryCancel": ("src/address.xl", "xrtRudpDiscoveryCancel"),
    "address_DiscoveryState": ("include/xlang_xrudp_address.h", "xrtRudpDiscoveryState(job, state)"),
    "address_PunchInit": ("src/address.xl", "xrtRudpPunchInit"),
    "address_PunchNext": ("include/xlang_xrudp_address.h", "xrtRudpPunchNext(job, now, output, capacity, written, target, index, next)"),
    "address_PunchSent": ("src/address.xl", "xrtRudpPunchSent"),
    "address_PunchReject": ("src/address.xl", "xrtRudpPunchReject"),
    "address_PunchCancel": ("src/address.xl", "xrtRudpPunchCancel"),
    "address_PunchState": ("include/xlang_xrudp_address.h", "xrtRudpPunchState(job, state)"),
    "address_interval": ("src/address.xl", "uint64 XRUDP_PUNCH_INTERVAL_US"),
    "address_type": ("src/address.xl", "c_ushort XRUDP_STUN_BINDING_INDICATION"),
    "address_wire": ("src/address.xl", "c_uchar[16] Address"),
    "address_transaction": ("src/address.xl", "c_uchar[12] Transaction"),
    "address_unknown": ("src/address.xl", "c_ushort[16] Unknown"),
    "address_mapped": ("src/address.xl", "Address Mapped"),
    "address_remote": ("src/address.xl", "c_ushort RemoteError"),
    "address_candidate": ("src/address.xl", "Address Address"),
    "address_targets": ("src/address.xl", "PunchCandidate[8] Candidates"),
    "address_discovery_open": ("src/address.xl", "@factory(0,0,_rollbackDiscovery)"),
    "address_punch_open": ("src/address.xl", "@factory(0,0,_rollbackPunch)"),
    "address_request_id": ("src/address.xl", "request(c_uchar[12]"),
    "address_indication_id": ("src/address.xl", "indication(c_uchar[12]"),
    "address_response_id": ("src/address.xl", "response(c_uchar[12]"),
    "address_error_id": ("src/address.xl", "error(c_uchar[12]"),
    "address_error_list": ("src/address.xl", "@c_array_input(2,0,\"const uint16_t*\",\"value\")"),
    "address_punch_list": ("src/address.xl", "@c_array_input(1,0,\"const xrudpaddress*\",\"value\")"),
    "address_punch_state": ("src/address.xl", "@c_outputs(-1,4,5,6,7)"),
    "address_discovery_result": ("src/address.xl", "@c_outputs(-1,4,5)"),
    "address_discovery_input": ("src/address.xl", "input(Address source, Buffer packet"),
    "address_stun_input": ("src/address.xl", "decode(Buffer packet"),
    "address_drop_Discovery": ("native/address.c", ".DestroyUnadopted = dropDiscovery"),
    "address_clear_Discovery": ("native/address.c", "xrtSecureZero(raw, sizeof(xrudpdiscovery))"),
    "address_open_Discovery": ("include/xlang_xrudp_address.h", "xrtRudpDiscoveryInit(job,"),
    "address_drop_Punch": ("native/address.c", ".DestroyUnadopted = dropPunch"),
    "address_clear_Punch": ("native/address.c", "xrtSecureZero(raw, sizeof(xrudppunch))"),
    "address_open_Punch": ("include/xlang_xrudp_address.h", "xrtRudpPunchInit(job,"),
    "stream_ReceiveDestroy": ("native/stream.c", "xrtRudpReceiveDestroy(raw)"),
    "stream_ReceiveAllocationSize": ("include/xlang_xrudp_stream.h", "xrtRudpReceiveAllocationSize(capacity, output)"),
    "stream_ReceiveCreate": ("include/xlang_xrudp_stream.h", "xrtRudpReceiveCreate(capacity, initialLimit, output)"),
    "stream_ReceiveState": ("include/xlang_xrudp_stream.h", "xrtRudpReceiveState(stream, output)"),
    "stream_ReceiveRestart": ("src/stream.xl", "xrtRudpReceiveRestart"),
    "stream_ReceiveReady": ("src/stream.xl", "xrtRudpReceiveReady"),
    "stream_ReceiveCheck": ("include/xlang_xrudp_stream.h", "xrtRudpReceiveCheck(stream, offset, data, size, fin, change)"),
    "stream_ReceivePush": ("include/xlang_xrudp_stream.h", "xrtRudpReceivePush(stream, offset, data, size, fin, change)"),
    "stream_ReceiveCheckBatch": ("include/xlang_xrudp_stream.h", "xrtRudpReceiveCheckBatch(frames, count, credit, change)"),
    "stream_ReceivePushBatch": ("include/xlang_xrudp_stream.h", "xrtRudpReceivePushBatch(frames, count, credit, change)"),
    "stream_ReceiveRead": ("include/xlang_xrudp_stream.h", "xrtRudpReceiveRead(stream, output, capacity, count)"),
    "stream_ReceivePeek": ("include/xlang_xrudp_stream.h", "xrtRudpReceivePeek(stream, offset, output, capacity, count)"),
    "stream_ReceiveExtend": ("src/stream.xl", "xrtRudpReceiveExtend"),
    "stream_ReceiveStop": ("include/xlang_xrudp_stream.h", "xrtRudpReceiveStop(stream, reason, change)"),
    "stream_ReceiveReset": ("include/xlang_xrudp_stream.h", "xrtRudpReceiveReset(stream, finalOffset, reason, change)"),
    "stream_TransmitDestroy": ("native/stream.c", "xrtRudpTransmitDestroy(raw)"),
    "stream_TransmitAllocationSize": ("include/xlang_xrudp_stream.h", "xrtRudpTransmitAllocationSize(capacity, output)"),
    "stream_TransmitCreate": ("include/xlang_xrudp_stream.h", "xrtRudpTransmitCreate(capacity, peerLimit, output)"),
    "stream_TransmitState": ("include/xlang_xrudp_stream.h", "xrtRudpTransmitState(stream, output)"),
    "stream_TransmitRestart": ("src/stream.xl", "xrtRudpTransmitRestart"),
    "stream_TransmitWrite": ("include/xlang_xrudp_stream.h", "xrtRudpTransmitWrite(stream, data, size, written)"),
    "stream_TransmitMessageWrite": ("src/stream.xl", "xrtRudpTransmitMessageWrite"),
    "stream_TransmitFinish": ("src/stream.xl", "xrtRudpTransmitFinish"),
    "stream_TransmitSetLimit": ("src/stream.xl", "xrtRudpTransmitSetLimit"),
    "stream_TransmitPeek": ("include/xlang_xrudp_stream.h", "xrtRudpTransmitPeek(stream, probe, output, capacity, frame)"),
    "stream_TransmitMarkSent": ("include/xlang_xrudp_stream.h", "xrtRudpTransmitMarkSent(stream, offset, size, fin, change)"),
    "stream_TransmitResolve": ("include/xlang_xrudp_stream.h", "xrtRudpTransmitResolve(stream, offset, size, fin, acknowledged, change)"),
    "stream_TransmitCancel": ("include/xlang_xrudp_stream.h", "xrtRudpTransmitCancel(stream, change)"),
    "stream_MessageDestroy": ("native/stream.c", "xrtRudpMessageDestroy(raw)"),
    "stream_MessageAllocationSize": ("include/xlang_xrudp_stream.h", "xrtRudpMessageAllocationSize(maximum, output)"),
    "stream_MessageCreate": ("include/xlang_xrudp_stream.h", "xrtRudpMessageCreate(maximum, output)"),
    "stream_MessageState": ("include/xlang_xrudp_stream.h", "xrtRudpMessageState(stream, output)"),
    "stream_MessageRestart": ("src/stream.xl", "xrtRudpMessageRestart"),
    "stream_MessagePush": ("include/xlang_xrudp_stream.h", "xrtRudpMessagePush(stream, data, size, consumed)"),
    "stream_MessagePeek": ("include/xlang_xrudp_stream.h", "xrtRudpMessagePeek(stream, size)"),
    "stream_MessageRead": ("include/xlang_xrudp_stream.h", "xrtRudpMessageRead(stream, output, capacity, size)"),
    "stream_MessageFinish": ("src/stream.xl", "xrtRudpMessageFinish"),
    "stream_MessageReset": ("src/stream.xl", "xrtRudpMessageReset"),
    "stream_rx_limit": ("src/stream.xl", "c_uint XRUDP_RECEIVE_CAPACITY_MAX"),
    "stream_tx_limit": ("src/stream.xl", "c_uint XRUDP_TRANSMIT_CAPACITY_MAX"),
    "stream_rx_state": ("src/stream.xl", "uint64 ReadOffset"),
    "stream_rx_delta": ("src/stream.xl", "uint64 ConsumedDelta"),
    "stream_rx_streams": ("src/stream.xl", "c_uint Streams"),
    "stream_tx_state": ("src/stream.xl", "uint64 PendingBytes"),
    "stream_tx_frame": ("src/stream.xl", "c_uint Fin\n"),
    "stream_tx_delta": ("src/stream.xl", "c_uint NewFinAcknowledged"),
    "stream_msg_state": ("src/stream.xl", "bool Ready"),
    "stream_rx_factory": ("src/stream.xl", "@factory(2,0,_destroyReceive)"),
    "stream_tx_factory": ("src/stream.xl", "@factory(2,0,_destroyTransmit)"),
    "stream_msg_factory": ("src/stream.xl", "@factory(1,0,_destroyMessage)"),
    "stream_batch_receiver": ("src/stream.xl", "@c_array_field(0,\"Receive\",0,\"view_raw\")"),
    "stream_batch_offset": ("src/stream.xl", "@c_array_field(0,\"Offset\",1,\"value\")"),
    "stream_batch_data": ("src/stream.xl", "@c_array_span_field(0,\"Data\",\"Size\",2,\"const void*\",\"size_t\")"),
    "stream_batch_fin": ("src/stream.xl", "@c_array_field(0,\"Fin\",3,\"value\")"),
    "stream_batch_credit": ("src/stream.xl", "int count, uint64 remainingCredit"),
    "stream_ack": ("src/stream.xl", "bool acknowledged"),
    "stream_read": ("src/stream.xl", "read(Buffer? output)"),
    "stream_probe": ("src/stream.xl", "peek(bool probe"),
    "stream_input": ("src/stream.xl", "func check(uint64 offset, Buffer data"),
    "stream_output": ("src/stream.xl", "func peek(uint64 offset, Buffer output"),
    "stream_drop_Receive": ("native/stream.c", ".Destroy = dropReceive"),
    "stream_drop_Transmit": ("native/stream.c", ".Destroy = dropTransmit"),
    "stream_drop_Message": ("native/stream.c", ".Destroy = dropMessage"),
    "recovery_rtt_unit": ("src/recovery.xl", "uint64 XRUDP_INITIAL_RTT_US"),
    "recovery_ack_range": ("src/recovery.xl", "uint64 First"),
    "recovery_rtt_minimum": ("src/recovery.xl", "uint64 MinimumUs"),
    "recovery_sent_bytes": ("src/recovery.xl", "c_uint Bytes"),
    "recovery_ledger_time": ("src/recovery.xl", "uint64 LastNowUs"),
    "recovery_progress": ("src/recovery.xl", "c_uint NewlyAckedEliciting"),
    "recovery_avoidance": ("src/recovery.xl", "uint64 AvoidanceCredit"),
    "recovery_cc_fraction": ("src/recovery.xl", "c_double CubicFraction"),
    "recovery_set_init": ("src/recovery.xl", "@factory(0,_rollbackAckSet)"),
    "recovery_set_contains": ("src/recovery.xl", "xrtRudpAckSetContains"),
    "recovery_decode_ack": ("src/recovery.xl", "func decode(Buffer frame)"),
    "recovery_ack_open": ("src/recovery.xl", "@c_inplace(\"xrudpack\")"),
    "recovery_timer_open": ("src/recovery.xl", "@factory(0,0,_rollbackRtt)"),
    "recovery_sample": ("src/recovery.xl", "xrtRudpRttSample"),
    "recovery_sent_state": ("src/recovery.xl", "xl6RudpSentState"),
    "recovery_sent_after": ("src/recovery.xl", "@factory(2,0,_destroySentWindow)"),
    "recovery_event_lifetime": ("src/recovery.xl", "@factory(1,0,_freeSentEvents)"),
    "recovery_ledger_close": ("src/recovery.xl", "xrtRudpSentDestroy"),
    "recovery_record": ("src/recovery.xl", "xrtRudpSentRecord"),
    "recovery_capacity": ("src/recovery.xl", "xrtRudpSentCanRecordAck"),
    "recovery_preflight": ("src/recovery.xl", "@c_outputs(-1,3,4) func checkAcknowledge"),
    "recovery_commit": ("src/recovery.xl", "@c_outputs(-1,4,5) func acknowledge"),
    "recovery_batch_time": ("src/recovery.xl", "uint64 lossDelayUs, uint64 ackOnlyAgeUs"),
    "recovery_cc_open": ("src/recovery.xl", "@c_inplace(\"xrudpcongestion\") func openAlgorithm"),
    "recovery_cc_algorithm": ("src/recovery.xl", "xrtRudpCongestionInitAlgorithm"),
    "recovery_cc_send": ("src/recovery.xl", "xrtRudpCongestionOnSent"),
    "recovery_cc_limited": ("src/recovery.xl", "bool applicationLimited=false"),
    "recovery_cc_collapse": ("src/recovery.xl", "xrtRudpCongestionCollapse"),
    "recovery_range_delay": ("include/xlang_xrudp_recovery.h", "return ack->DelayUs"),
    "recovery_range_time": ("include/xlang_xrudp_recovery.h", "return set->LargestAtUs"),
    "recovery_ack_encode": ("include/xlang_xrudp_recovery.h", "set, now, output, capacity, written"),
    "recovery_ack_decode": ("include/xlang_xrudp_recovery.h", "data, size, ack"),
    "recovery_rtt_shift": ("include/xlang_xrudp_recovery.h", "state, backoff, &interval"),
    "recovery_rtt_delay": ("include/xlang_xrudp_recovery.h", "xrtRudpRttLossDelay(state, &interval)"),
    "recovery_sent_index": ("include/xlang_xrudp_recovery.h", "batch->Items + batch->Count"),
    "recovery_append_check": ("include/xlang_xrudp_recovery.h", "if (batch->Count == batch->Capacity) return XRUDP_BACKPRESSURE"),
    "recovery_batch_length": ("include/xlang_xrudp_recovery.h", "batch->Count += *count;"),
    "recovery_event_tail": ("include/xlang_xrudp_recovery.h", "now, xl6RudpSentTail(batch)"),
    "recovery_cancel_retire": ("include/xlang_xrudp_recovery.h", "xrtRudpSentAbort(window,"),
    "recovery_loss_retire": ("include/xlang_xrudp_recovery.h", "xrtRudpSentDiscardPacket(window, number, now, event)"),
    "recovery_path_retire": ("include/xlang_xrudp_recovery.h", "xrtRudpSentDiscardPath(window, now"),
    "recovery_loss_delay": ("include/xlang_xrudp_recovery.h", "window, delay, age, now"),
    "recovery_cc_due": ("include/xlang_xrudp_recovery.h", "result == XRUDP_OK || result == XRUDP_TIMEOUT"),
    "recovery_apply_feedback": ("include/xlang_xrudp_recovery.h", "batch->Count, now, limited"),
    "recovery_cc_snapshot": ("include/xlang_xrudp_recovery.h", "*output = *state;"),
    "recovery_range_bounds": ("native/recovery.c", "index >= count"),
    "recovery_range_count": ("native/recovery.c", "getRange(ack->Ranges, ack->Count"),
    "recovery_sent_set": ("native/recovery.c", "getRange(set->Ranges, set->Count"),
    "recovery_storage": ("native/recovery.c", "DestroyUnadopted = freeRecord"),
    "recovery_event_bounds": ("native/recovery.c", "index >= batch->Count"),
    "recovery_event_overflow": ("native/recovery.c", "SIZE_MAX - sizeof(XL6RudpSentEvents)"),
    "recovery_window_drop": ("native/recovery.c", "xrtRudpSentDestroy(raw)"),
    "result_type": ("src/wire.xl", "c_int XRUDP_OK"),
    "missing_constant": ("src/wire.xl", "export const c_uint XRUDP_FRAMES_MAX = 64"),
    "high_word": ("src/wire.xl", "uint64 ConnectionHigh"),
    "payload_size": ("src/wire.xl", "c_ushort PayloadSize"),
    "payload_offset": ("src/wire.xl", "c_size PayloadOffset"),
    "flags": ("src/wire.xl", "c_uchar Flags"),
    "next": ("src/wire.xl", "c_size Next"),
    "packet": ("src/wire.xl", "xl6RudpPacketDecode"),
    "packet_overload": ("src/wire.xl", "func packetEncode(Buffer output, WireHeader header, Buffer payload)"),
    "frame_input": ("src/wire.xl", "func frameNext(bytes input"),
    "frame_append": ("src/wire.xl", "func frameAppend(Buffer output"),
    "in_place": ("src/wire.xl", "func packetEncodeInPlace"),
    "frame_in_place": ("src/wire.xl", "func frameAppendInPlace"),
    "slice": ("src/wire.xl", "@c_output_view(3,\"bytes\")"),
    "replay_init": ("src/wire.xl", "@c_inplace(\"xrudpreplay\")"),
    "replay_check": ("src/wire.xl", "xrtRudpReplayCheck"),
    "replay_accept": ("src/wire.xl", "xrtRudpReplayAccept"),
    "replay_bits": ("src/wire.xl", "func word("),
    "largest": ("src/wire.xl", "func largest("),
    "channel_type": ("src/datagram.xl", "c_uchar Priority"),
    "replace": ("src/datagram.xl", "bool ReplacePending"),
    "weight": ("src/datagram.xl", "c_ushort Weight"),
    "sequence": ("src/datagram.xl", "uint64 Sequence"),
    "deadline": ("src/datagram.xl", "uint64 DeadlineUs"),
    "state": ("src/datagram.xl", "uint64 DroppedMode"),
    "channel_state": ("src/datagram.xl", "uint64 ReceiveSequence"),
    "queue_config": ("src/datagram.xl", "c_uint PayloadCapacity"),
    "initializer": ("src/datagram.xl", "xrtRudpDatagramConfigInit"),
    "rollback": ("src/datagram.xl", "@factory(1,0,_destroyDatagrams)"),
    "drop": ("src/datagram.xl", "@c_result(\"local_drop\")"),
    "pool_abort": ("src/datagram.xl", "xrtRudpDatagramAbort"),
    "configure": ("src/datagram.xl", "xrtRudpDatagramConfigure"),
    "read": ("src/datagram.xl", "func read(Buffer? output"),
    "peek": ("src/datagram.xl", "@c_output_view(3,\"bytes\")"),
    "peek_info": ("src/datagram.xl", "func peekSendInfo("),
    "input": ("src/datagram.xl", "func input(c_uint id, bool sequenced, uint64 sequence, Buffer data"),
    "sent": ("src/datagram.xl", "xrtRudpDatagramSent"),
    "clock": ("src/datagram.xl", "xrtRudpDatagramMaintain"),
    "header": ("native/wire.c", "readWord(h->ConnectionId + 8)"),
    "encode": ("native/wire.c", "writeWord(h.ConnectionId, header->ConnectionHigh)"),
    "packet_range": ("native/wire.c", "packet.Payload - (const unsigned char*)input"),
    "frame_range": ("native/wire.c", "frame.Data - (const unsigned char*)input"),
    "cursor": ("native/wire.c", "output->Next = offset"),
    "bounds": ("native/wire.c", "size > input.Size - offset"),
    "word_bounds": ("native/wire.c", "index >= XRUDP_REPLAY_WORDS"),
    "owner": ("native/wire.c", "DestroyUnadopted = dropReplay"),
    "decoder": ("native/wire.c", "input, size, &packet"),
    "encoder": ("native/wire.c", "written, &h, payload, size"),
    "iterator": ("native/wire.c", "&offset, &frame"),
    "precondition": ("include/xlang_xrudp_wire.h", "offset > capacity || header->PayloadSize"),
    "overlap": ("include/xlang_xrudp_wire.h", "start > capacity || size"),
    "append": ("include/xlang_xrudp_wire.h", "capacity - offset, written"),
    "frames": ("include/xlang_xrudp_wire.h", "input, size, count"),
    "reset": ("include/xlang_xrudp_wire.h", "#define xl6RudpReplayReset xrtRudpReplayInit"),
    "metadata": ("include/xlang_xrudp_datagram.h", "*info = view.Info"),
    "snapshot": ("include/xlang_xrudp_datagram.h", "{view.Data, view.Info.Size}"),
    "write": ("include/xlang_xrudp_datagram.h", "now, deadline, &value"),
    "copy_seen": ("include/xlang_xrudp_datagram.h", "if (result == XRUDP_OK) *sequence"),
    "trim": ("include/xlang_xrudp_datagram.h", "pool, maximum, count"),
    "read_size": ("include/xlang_xrudp_datagram.h", "capacity, now, info"),
    "select": ("include/xlang_xrudp_datagram.h", "xrtRudpDatagramPeekSend(pool, &view)"),
    "pool_destroy": ("native/datagram.c", "xrtRudpDatagramDestroy(raw)"),
    "pool_finalizer": ("native/datagram.c", ".Destroy = dropDatagrams"),
}


def mutation_test(file, before):
    def test(self):
        self.reject(file, before, "missing_binding")

    return test


for name, replacements in MUTATIONS.items():
    setattr(RudpMappingTests, "test_" + name, mutation_test(*replacements))


if __name__ == "__main__":
    unittest.main()
