"""Compare four installed xlang/C pairs using offline inputs and private loopback peers."""

import argparse
from concurrent.futures import ThreadPoolExecutor
from hashlib import sha256
import json
import os
from pathlib import Path
from tempfile import TemporaryDirectory
import socket
import subprocess
import threading


PAIRS = {"net/mqtt": "xmqtt", "net/mqtt_tcp": "xmqtt",
         "database/redis": "xredis", "database/redis_live": "xredis"}


def digest(path):
    return sha256(path.read_bytes()).hexdigest()


def redis_fixture(server, stop):
    """Accept one local connection. Verify all keys and commands, including cleanup."""
    key, counter = b"local:example:live", b"local:example:counter"
    cases = [
        ([b"PING"], b"+PONG"),
        ([b"SET", key, b"hello"], b"+OK"),
        ([b"GET", key], b"$5\r\nhello"),
        ([b"SET", counter, b"0"], b"+OK"),
        ([b"EXISTS", counter], b":1"),
        ([b"INCR", counter], b":1"),
        ([b"DEL", counter], b":1"),
        ([b"EXISTS", counter], b":0"),
        ([b"DEL", key], b":1"),
    ]
    server.settimeout(0.5)
    while not stop.is_set():
        try:
            conn, _ = server.accept()
            break
        except socket.timeout:
            continue
    else:
        raise RuntimeError("No Redis client connection")
    with conn, conn.makefile("rb") as stream:
        conn.settimeout(30)
        for args, reply in cases:
            wire = b"*%d\r\n" % len(args) + b"".join(b"$%d\r\n" % len(v) + v + b"\r\n" for v in args)
            if stream.read(len(wire)) != wire:
                raise RuntimeError(f"Unexpected Redis command, expected {args[0]!r}")
            conn.sendall(reply + b"\r\n")


def execute(command, out, name, timeout, live=False):
    env = {k: v for k, v in os.environ.items() if k not in ("XLANG_SDK_ROOT", "XLANG_PACKAGE_PATH")
           and not k.startswith("REDIS_LIVE_")}
    env.update(TMP=str(out), TEMP=str(out), TMPDIR=str(out))
    with socket.socket() as server, ThreadPoolExecutor(1) as pool:
        stop = threading.Event()
        if live:
            server.bind(("127.0.0.1", 0))
            server.listen(1)
            env.update(REDIS_LIVE_PORT=str(server.getsockname()[1]), REDIS_LIVE_PREFIX="local:example")
            fixture = pool.submit(redis_fixture, server, stop)
        try:
            proc = subprocess.run(command, cwd=out, env=env, timeout=timeout, capture_output=True)
        finally:
            stop.set()
        (out / (name + ".out")).write_bytes(proc.stdout)
        (out / (name + ".err")).write_bytes(proc.stderr)
        if proc.returncode or proc.stderr:
            raise RuntimeError(f"{name} exited with {proc.returncode}: {proc.stderr[:400]!r}")
        if live:
            fixture.result()
    return proc.stdout.replace(b"\r\n", b"\n")


def verify_inputs(path, source, package):
    data = json.loads(path.read_bytes())
    files = {Path(v["path"]).resolve(): v["sha256"].lower() for v in data["files"]}
    if not data["complete"] or data.get("XLANG_PACKAGE_PATH"):
        raise ValueError(f"Incomplete or overridden build inputs for {source}")
    if source.suffix == ".xl":
        required = [package / "xlang.package.json"]
    else:
        header = "mqtt_311.h" if package.name == "xmqtt" else "redis_resp.h"
        required = [source.with_name(header), package / "vendor" / (package.name + ".h")]
    for item in [source, *required]:
        if files.get(item.resolve()) != digest(item):
            raise ValueError(f"Missing or changed input {item}")


def check(xl, out, timeout):
    runtime = xl.parent
    if out.is_relative_to(runtime):
        raise ValueError("Use a fresh output directory outside the SDK")
    out.mkdir(parents=True)
    results = {}
    for base, package in PAIRS.items():
        live = base.endswith("redis_live")
        expected = None
        for suffix in (".xl", "_c.c"):
            with TemporaryDirectory(dir=out, prefix="case-") as folder:
                work = Path(folder).resolve()
                source = runtime / "examples/extlibs" / (base + suffix)
                key = source.stem
                jit = execute([xl, "run", source], work, key + "-jit", timeout, live)
                binary = work / (key + (".exe" if os.name == "nt" else ""))
                inputs = work / (key + "-inputs.json")
                execute([xl, "build", source, "--input-report", inputs, "-o", binary], work, key + "-build", timeout)
                verify_inputs(inputs, source, runtime / "extlibs" / package)
                aot = execute([binary], work, key + "-aot", timeout, live)
                if not jit or jit != aot or (expected is not None and jit != expected):
                    raise ValueError(f"{key}: JIT, standalone and paired output must match and be nonempty")
                expected = jit
                results[key] = dict(source=digest(source), output=sha256(jit).hexdigest(),
                                    binary=digest(binary), inputs=digest(inputs))
            print("PASS", key, flush=True)
    (out / "results.json").write_text(json.dumps(results, indent=2) + "\n", encoding="utf8")
    return results


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", type=Path, required=True, help="xl beside the installed examples and packages")
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--timeout", type=int, default=300)
    args = parser.parse_args()
    try:
        check(args.xl.resolve(), args.out.resolve(), args.timeout)
    except (OSError, ValueError, RuntimeError, subprocess.SubprocessError) as error:
        parser.exit(1, f"Companion check failed: {error}\n")
