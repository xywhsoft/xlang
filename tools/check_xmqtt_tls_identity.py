"""Verify issued-client identities against a separate SSL peer on loopback."""

import argparse
import json
import os
from pathlib import Path
import socket
import ssl
import subprocess
from concurrent.futures import ThreadPoolExecutor

from check_xjwt import ROOT, run, sha256


SOURCE = ROOT / "lib/bindings/xmqtt/test/tls_client_identity.xl"


def receive(sock, count):
    data = bytearray()
    while len(data) < count:
        part = sock.recv(count - len(data))
        if not part:
            raise EOFError("the TLS byte peer closed before the complete MQTT packet")
        data.extend(part)
    return bytes(data)


def server(listener, context, expected_client, trusted):
    connection, _ = listener.accept()
    connection.settimeout(12)
    with connection:
        try:
            with context.wrap_socket(connection, server_side=True) as tls:
                if not trusted:
                    raise ValueError("TLS accepted an identity from the wrong authority")
                if tls.getpeercert(binary_form=True) != expected_client or tls.selected_alpn_protocol() != "mqtt":
                    raise ValueError("the TLS peer did not receive the expected client identity or protocol")
                payload = b"\x00\x04MQTT\x05\x02\x00\x00\x00\x00\x10mqtt-client-cert"
                expected = bytes((0x10, len(payload))) + payload
                if receive(tls, len(expected)) != expected:
                    raise ValueError("wrong MQTT CONNECT on the authenticated transport")
                tls.sendall(b"\x20\x03\x00\x00\x00")
                if receive(tls, 2) != b"\xe0\x00":
                    raise ValueError("wrong MQTT DISCONNECT on the authenticated transport")
                version = tls.version()
                with tls.unwrap():
                    return {"protocol": version, "authenticatedClose": True}
        except ssl.SSLError as error:
            if trusted:
                raise
            return {"refused": error.reason}


def qualify(xl, fixtures, out):
    out.mkdir(parents=True, exist_ok=False)
    exe = out / ("identity.exe" if os.name == "nt" else "identity")
    env = dict(os.environ)
    env.pop("XLANG_PACKAGE_PATH", None)
    package = xl.parent / "extlibs/xmqtt"
    inputs = [SOURCE, SOURCE.parent / "tls_client_fault_peer.c", "--inc-path", SOURCE.parent,
              "--inc-path", package / "include"]
    run([xl, "build", *inputs, "--native-linkage", "static", "-o", exe], out, env)
    commands = {"staticAot": [exe], "dynamicJit": [xl, "run", *inputs, "--native-linkage", "dynamic"]}
    rows = []
    for mode, command in commands.items():
        for version in (ssl.TLSVersion.TLSv1_2, ssl.TLSVersion.TLSv1_3):
            for trusted in (True, False):
                context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
                context.minimum_version = context.maximum_version = version
                context.verify_mode = ssl.CERT_REQUIRED
                context.load_verify_locations(fixtures / "ca.pem")
                context.load_cert_chain(fixtures / "server.pem", fixtures / "server.key")
                context.set_alpn_protocols(["mqtt"])
                label = "client" if trusted else "badclient"
                expected = ("verified mutual TLS and clean MQTT shutdown" if trusted else
                            "untrusted TLS client identity was rejected")
                with socket.socket() as listener, ThreadPoolExecutor(max_workers=1) as workers:
                    listener.settimeout(15)
                    listener.bind(("127.0.0.1", 0))
                    listener.listen(1)
                    variables = dict(env, XMQTT_TLS_FIXTURE_DIR=str(fixtures), XMQTT_TLS_FIXTURE_CLIENT=label,
                                     XMQTT_TLS_FIXTURE_PORT=str(listener.getsockname()[1]))
                    peer = workers.submit(server, listener, context, (fixtures / "client.der").read_bytes(), trusted)
                    result = subprocess.run(command, cwd=out, env=variables, capture_output=True, text=True, timeout=45)
                    if result.returncode or result.stdout.strip() != expected:
                        raise ValueError(f"{mode} {version.name} {label}: {result.stdout!r} {result.stderr!r}")
                    observation = peer.result(timeout=18)
                rows.append({"mode": mode, "version": version.name, "identity": label, "peer": observation, "stdout": expected})
                print(mode, version.name, label, expected, flush=True)
    public = {name: sha256(fixtures / name) for name in ("ca.der", "client.der", "badclient.der", "server.pem")}
    report = {"ssl": ssl.OPENSSL_VERSION, "compilerSha256": sha256(xl), "staticAotSha256": sha256(exe),
              "publicCertificates": public, "cases": rows}
    (out / "identity.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8", newline="\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", required=True, type=Path)
    parser.add_argument("--fixtures", required=True, type=Path,
                        help="temporary upstream run_mqtt_tls certificates and traditional DER client private keys")
    parser.add_argument("--out", required=True, type=Path)
    args = parser.parse_args()
    qualify(args.xl.resolve(), args.fixtures.resolve(), args.out.resolve())
