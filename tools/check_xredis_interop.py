"""Test a restored xredis package against a disposable loopback Redis server."""

import argparse
from contextlib import contextmanager
import json
import os
from pathlib import Path
import re
import shutil
import socket
import ssl
import subprocess
import sys
from tempfile import TemporaryDirectory
import time

from check_xhttp_native import ENGINE_NAMES
from check_xhttp_policy import artifacts
from check_xjwt import ROOT, binary_imports, run, sha256
from check_xredis import PACKAGE, check_installed
from stage_xjwt_dynamic import write_text


EXPECTED = "xredis RESP2 and RESP3 live pipeline, binary, server error, leases, shared pools and reconnect passed"


def credentials(folder, mutual):
    """Create fresh test-only credentials inside the server's temporary directory."""
    def openssl(*args):
        subprocess.run(["openssl", *args], check=True, cwd=folder, timeout=25,
                       stdout=subprocess.PIPE, stderr=subprocess.PIPE)

    openssl("req", "-x509", "-newkey", "rsa:2048", "-nodes", "-days", "1", "-sha256",
            "-keyout", "ca.key", "-out", "ca.pem", "-subj", "/CN=xredis loopback test CA",
            "-addext", "basicConstraints=critical,CA:TRUE", "-addext", "keyUsage=critical,keyCertSign")
    openssl("x509", "-in", "ca.pem", "-outform", "DER", "-out", "ca.der")
    for role in (("server", "client") if mutual else ("server",)):
        config = ("basicConstraints=critical,CA:FALSE\nkeyUsage=critical,digitalSignature\n"
                  f"extendedKeyUsage={role}Auth\n")
        if role == "server":
            config += "subjectAltName=DNS:localhost,IP:127.0.0.1\n"
        (folder / "leaf.ext").write_text(config, encoding="ascii")
        openssl("req", "-new", "-newkey", "rsa:2048", "-nodes", "-keyout", role + ".key",
                "-out", "leaf.csr", "-subj", "/CN=" + ("localhost" if role == "server" else "test-client"))
        openssl("x509", "-req", "-in", "leaf.csr", "-CA", "ca.pem", "-CAkey", "ca.key", "-CAcreateserial",
                "-days", "1", "-sha256", "-out", role + ".pem", "-extfile", "leaf.ext")
    if mutual:
        openssl("x509", "-in", "client.pem", "-outform", "DER", "-out", "client.der")
        openssl("rsa", "-in", "client.key", "-traditional", "-outform", "DER", "-out", "client-key.der")


def server_identity(port, folder=None, mutual=False):
    with socket.create_connection(("127.0.0.1", port), timeout=2) as raw:
        if folder:
            context = ssl.create_default_context(cafile=str(folder / "ca.pem"))
            if mutual:
                context.load_cert_chain(folder / "client.pem", folder / "client.key")
            connection = context.wrap_socket(raw, server_hostname="localhost")
        else:
            connection = raw
        with connection:
            return read_identity(connection)


def read_identity(connection):
    connection.sendall(b"*2\r\n$4\r\nINFO\r\n$6\r\nserver\r\n")
    with connection.makefile("rb") as stream:
        header = stream.readline(64)
        if not re.fullmatch(rb"\$\d{1,6}\r\n", header):
            raise ValueError("missing Redis server identity")
        payload = stream.read(int(header[1:]))
    values = dict(line.split(":", 1) for line in payload.decode("utf8").splitlines() if ":" in line)
    return {key: values[key] for key in ("redis_version", "process_id", "run_id")}


def serve(transport):
    binary = shutil.which("redis-server")
    if not binary:
        raise FileNotFoundError("redis-server must be on the server host's PATH")
    with TemporaryDirectory(prefix="xredis-live-") as folder:
        with socket.socket() as reservation:
            reservation.bind(("127.0.0.1", 0))
            port = reservation.getsockname()[1]
        tls = Path(folder) if transport != "plain" else None
        mutual = transport == "mtls"
        command = [binary, "--bind", "127.0.0.1", "--port", "0" if tls else str(port), "--protected-mode", "yes",
                   "--dir", folder, "--daemonize", "no", "--appendonly", "no", "--save", ""]
        public = {}
        if tls:
            credentials(tls, mutual)
            command += ["--tls-port", str(port), "--tls-cert-file", "server.pem", "--tls-key-file", "server.key",
                        "--tls-ca-cert-file", "ca.pem", "--tls-auth-clients", "yes" if mutual else "no"]
            public = {p.name: sha256(p) for p in tls.glob("*.pem")}
        log = Path(folder) / "redis.log"
        with log.open("wb") as output, subprocess.Popen(command, cwd=folder, stdout=output,
                stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL) as child:
            try:
                deadline = time.monotonic() + 12
                while child.poll() is None and time.monotonic() < deadline:
                    try:
                        identity = server_identity(port, tls, mutual)
                    except OSError:
                        time.sleep(0.05)
                        continue
                    if int(identity["process_id"]) != child.pid or child.poll() is not None:
                        raise ValueError("loopback address does not belong to the temporary process")
                    if mutual:
                        try:
                            server_identity(port, tls, False)
                        except (ssl.SSLError, ConnectionResetError):
                            pass
                        else:
                            raise ValueError("Redis accepted a peer without client authentication")
                    print(json.dumps(dict(port=port, identity=identity, binary=binary, sha256=sha256(Path(binary)),
                                          fixture=folder if tls else None, public=public, transport=transport)),
                          flush=True)
                    # Parent closure also delivers EOF. Never shut down a server by port.
                    sys.stdin.readline()
                    if child.poll() is not None:
                        raise RuntimeError("temporary Redis server exited during verification")
                    break
                else:
                    raise RuntimeError(log.read_text(encoding="utf8", errors="replace")[-1200:])
            finally:
                if child.poll() is None:
                    child.terminate()
                    try:
                        child.wait(10)
                    except subprocess.TimeoutExpired:
                        child.kill()
                        child.wait()


@contextmanager
def instance(wsl, transport):
    if wsl:
        command = ["wsl.exe", "-d", wsl, "--", "python3", "-B", "-u", "tools/check_xredis_interop.py", "--serve"]
    else:
        command = [sys.executable, "-B", "-u", str(Path(__file__).resolve()), "--serve"]
    command.extend(["--transport", transport])
    with TemporaryDirectory(prefix="xredis-peer-") as local, subprocess.Popen(
            command, cwd=ROOT, stdin=subprocess.PIPE, stdout=subprocess.PIPE) as child:
        try:
            line = child.stdout.readline()
            if not line:
                raise RuntimeError("temporary Redis supervisor did not start")
            server = json.loads(line)
            tls = Path(local) if transport != "plain" else None
            mutual = transport == "mtls"
            if server["transport"] != transport:
                raise ValueError("wrong server transport")
            if tls:
                source = Path(server["fixture"])
                if wsl:
                    source = Path(r"\\wsl.localhost" + "\\" + wsl) / server["fixture"].lstrip("/")
                names = ["ca.pem", "ca.der"]
                if mutual:
                    names.extend(["client.der", "client-key.der", "client.pem", "client.key"])
                for name in names:
                    shutil.copyfile(source / name, tls / name)
                server["clientDir"] = str(tls)
            deadline = time.monotonic() + 12
            while True:
                try:
                    identity = server_identity(server["port"], tls, mutual)
                    break
                except OSError:
                    if time.monotonic() >= deadline:
                        raise
                    time.sleep(0.1)
            if identity != server["identity"]:
                raise ValueError("the client and supervisor reached different servers")
            yield server
            if server_identity(server["port"], tls, mutual) != identity:
                raise ValueError("Redis instance changed during the test")
        finally:
            child.stdin.close()
            if child.wait(timeout=30):
                raise RuntimeError("temporary Redis supervisor failed")


def check(xl, out, wsl, transport):
    package = xl.parent / "extlibs/xredis"
    check_installed(package)
    providers = artifacts(package)
    test = PACKAGE / "test/client_interop.xl"
    out.mkdir(parents=True)
    env = dict(os.environ)
    env.pop("XLANG_PACKAGE_PATH", None)
    env.pop("XREDIS_TEST_TLS_DIR", None)
    env.pop("XREDIS_TEST_AUTH", None)
    compiled = {}
    results = {}
    for mode in ("static", "dynamic"):
        work = out / mode
        work.mkdir()
        image = work / ("live.exe" if os.name == "nt" else "live")
        inputs = work / "inputs.json"
        run([xl, "build", test, "--native-linkage", mode, "--input-report", inputs, "-o", image],
            work, env, timeout=240)
        proof = json.loads(inputs.read_bytes())
        files = {Path(item["path"]).resolve(): item["sha256"] for item in proof["files"]}
        if (not proof["complete"] or proof.get("XLANG_PACKAGE_PATH")
                or proof["artifact"]["sha256"] != sha256(image)
                or any(files.get(path) != sha256(path) for path in (
                    test, test.parent / "fixtures/pool_peer.xl", test.parent / "fixtures/client_idle.xl",
                    providers[mode], package / "src/tracking.xl", package / "src/role.xl",
                    package / "src/client.xl", package / "src/pool.xl",
                    package / "src/session.xl", package / "src/subscriptions.xl"))):
            raise ValueError(f"unexpected {mode} inputs")
        imports = binary_imports(image, work, env, run)
        names = {key.lower() for key in imports}
        if (not names or names & ENGINE_NAMES or (providers["dynamic"].name.lower() in names) != (mode == "dynamic")):
            raise ValueError(f"unexpected imports: {imports}")
        active = dict(env)
        if mode == "dynamic":
            copied = Path(shutil.copy2(providers[mode], work))
            if sha256(copied) != sha256(providers[mode]):
                raise ValueError("provider changed while copying")
            if os.name != "nt":
                active["LD_LIBRARY_PATH"] = str(work)
        compiled[mode] = image, active
        results[mode] = dict(imageSha256=sha256(image), inputsSha256=sha256(inputs),
                             providerSha256=sha256(providers[mode]), imports=imports)
    with instance(wsl, transport) as server:
        port = str(server["port"])
        for mode, (image, active) in compiled.items():
            if transport != "plain":
                for settings in (env, active):
                    settings["XREDIS_TEST_TLS_DIR"] = server["clientDir"]
                    settings["XREDIS_TEST_AUTH"] = "required" if transport == "mtls" else "none"
            results[mode]["jit"] = run([xl, "run", test, "--native-linkage", mode, "--", port], out, env, EXPECTED)
            results[mode]["aot"] = run([image, port], image.parent, active, EXPECTED)
            print(mode, EXPECTED)
    report = dict(testSha256=sha256(test), compilerSha256=sha256(xl), harnessSha256=sha256(Path(__file__)),
                  serverSha256=server["sha256"], serverVersion=server["identity"]["redis_version"],
                  serverHost=wsl or "local", transport=transport, publicCertificates=server["public"],
                  rejectedMissingIdentity=transport == "mtls", modes=results)
    write_text(out / "report.json", json.dumps(report, indent=2) + "\n")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--serve", action="store_true", help=argparse.SUPPRESS)
    parser.add_argument("--transport", choices=["plain", "tls", "mtls"], default="plain")
    parser.add_argument("--wsl", help="use redis-server in this WSL distribution for a Windows client")
    parser.add_argument("--xl", type=Path)
    parser.add_argument("--out", type=Path)
    args = parser.parse_args()
    if args.serve:
        serve(args.transport)
        return
    if not args.xl or not args.out:
        parser.error("supply --xl and --out")
    check(args.xl.resolve(), args.out.resolve(), args.wsl, args.transport)


if __name__ == "__main__":
    main()
