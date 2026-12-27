"""Check the Modbus client against a private loopback peer without any live device."""

import argparse
from concurrent.futures import ThreadPoolExecutor
from hashlib import sha256
import json
import os
from pathlib import Path
import socket
import struct
import subprocess
import tempfile
import threading
import time


HERE = Path(__file__).resolve().parent
RUNTIME = HERE.parents[2] / "release" / "win_x64"
PROGRAM = HERE / "modbus_loopback.xl"
READ = (3, 10, 2)
WRITE = (6, 65535, 43981)
VALUES = bytes.fromhex("03041234ffff")


def exact(conn, size):
    data = bytearray()
    while len(data) < size:
        block = conn.recv(size - len(data))
        if not block:
            raise ValueError(f"short request {data.hex()}")
        data.extend(block)
    return data


def frame(tx, pdu, unit=17):
    return struct.pack(">HHHB", tx, 0, len(pdu) + 1, unit) + pdu


def reply(conn, tx, scenario, request):
    if scenario == 1:
        return frame(tx ^ 1, VALUES)
    if scenario == 2:
        return frame(tx, VALUES, 18)
    if scenario == 3:
        return frame(tx, b"\x04" + VALUES[1:])
    if scenario == 4:
        return frame(tx, bytes.fromhex("03020001"))
    if scenario in (5, 6):
        request[9 if scenario == 5 else 11] ^= 1
        return request
    if scenario in (7, 8, 9):
        # No body. A bad protocol ID or impossible length must fail on the header alone.
        proto, length = {7: (1, 7), 8: (0, 2), 9: (0, 255)}[scenario]
        return struct.pack(">HHH", tx, proto, length)
    if scenario == 10:
        return frame(tx, bytes.fromhex("830200"))
    if scenario == 11:
        conn.sendall(frame(tx, VALUES)[:-1])
        conn.shutdown(socket.SHUT_WR)
        return b""
    if scenario == 12:
        # Do not let a second read restart the five-second deadline.
        wire = frame(tx, VALUES)
        conn.sendall(wire[:3])
        time.sleep(2.5)
        return wire[3:-1]
    if scenario == 13:
        return frame(tx, VALUES)
    raise ValueError(f"unknown scenario {scenario}")


def serve(server, stop):
    transactions = []
    server.settimeout(0.25)
    timeout_seconds = None
    for scenario in range(14):
        while not stop.is_set():
            try:
                conn, _ = server.accept()
                break
            except socket.timeout:
                continue
        else:
            raise ValueError(f"client quit before scenario {scenario}")
        with conn:
            conn.settimeout(10)
            conn.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
            cases = [WRITE if scenario in (5, 6) else READ]
            if scenario == 0:
                cases = [READ, WRITE, READ, WRITE, (3, 65411, 125)]
            for i, expected in enumerate(cases):
                raw = exact(conn, 12)
                tx, proto, length, unit, fc, addr, value = struct.unpack(">HHHBBHH", raw)
                if (proto, length, unit) != (0, 6, 17) or (fc, addr, value) != expected:
                    raise ValueError(f"unexpected request {raw.hex()} in scenario {scenario}")
                if tx in transactions:
                    raise ValueError("repeated transaction")
                transactions.append(tx)
                if scenario == 0:
                    data = [
                        frame(tx, VALUES), raw, frame(tx, b"\x83\x02"), frame(tx, b"\x86\x02"),
                        frame(tx, b"\x03\xfa" + struct.pack(">125H", *range(125))),
                    ][i]
                    for part in (data[:2], data[2:6], data[6:8], data[8:]):
                        conn.sendall(part)
                        time.sleep(0.01)
                else:
                    start = time.monotonic()
                    response = reply(conn, tx, scenario, raw)
                    if response:
                        conn.sendall(response)
            try:
                if conn.recv(1):
                    raise ValueError(f"unexpected extra request in scenario {scenario}")
            except ConnectionResetError:
                if scenario in (0, 13):
                    raise
            if scenario == 12:
                timeout_seconds = time.monotonic() - start
                if not 4.5 <= timeout_seconds < 7:
                    raise ValueError(f"exchange lasted {timeout_seconds} s")
    return {"connections": 14, "requests": len(transactions), "timeoutSeconds": round(timeout_seconds, 3)}


def execute(argv, out, env):
    proc = subprocess.run(argv, cwd=out, env=env, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                          encoding="utf-8", errors="replace", timeout=100)
    if proc.returncode:
        raise RuntimeError(f"{argv} failed ({proc.returncode})\n{proc.stdout}{proc.stderr}")
    return proc.stdout


def exercise(argv, out, env):
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as server, ThreadPoolExecutor(1) as pool:
        server.bind(("127.0.0.1", 0))
        server.listen()
        stop = threading.Event()
        peer = pool.submit(serve, server, stop)
        try:
            result = execute(argv, out, dict(env, XL_MODBUS_FIXTURE_PORT=str(server.getsockname()[1])))
        except RuntimeError as failure:
            stop.set()
            try:
                peer.result()
            except Exception as error:
                raise failure from error
            raise
        finally:
            stop.set()
        counts = peer.result()
        if result != "modbus loopback ok\n" or counts["requests"] != 18:
            raise ValueError(f"unexpected client or peer result {result!r} {counts}")
        return counts


def check(cli, packages, filesystem_cli):
    with tempfile.TemporaryDirectory(prefix="modbus-check-") as folder:
        out = Path(folder).resolve()
        env = dict(os.environ, TEMP=str(out), TMP=str(out), TMPDIR=str(out),
                   PATH=str(cli.parent) + os.pathsep + os.environ["PATH"],
                   XLANG_PACKAGE_PATH=str(packages))
        image = out / ("loopback.exe" if os.name == "nt" else "loopback")
        report = out / "inputs.json"
        package = packages / "modbus"
        required = [PROGRAM, package / "xlang.package.json", package / "src/modbus.xl",
                    package / "modbus_native.c", package / "modbus_native.h"]

        def snapshot():
            return {p: sha256(p.read_bytes()).hexdigest() for p in required}

        previous = snapshot()
        execute([cli, "check", PROGRAM], out, env)
        receipt = [] if filesystem_cli else ["--input-report", report]
        execute([cli, "build", PROGRAM, *receipt, "-o", image], out, env)
        if not filesystem_cli:
            data = json.loads(report.read_bytes())
            inputs = {Path(row["path"]).resolve(): row["sha256"].lower() for row in data["files"]}
            if not data["complete"] or not previous.items() <= inputs.items():
                raise ValueError("incomplete or unexpected Modbus build inputs")
        with ThreadPoolExecutor(2) as pool:
            jit = pool.submit(exercise, [cli, "run", PROGRAM], out, env)
            exe = pool.submit(exercise, [image], out, env)
            results = {"jit": jit.result(), "exe": exe.result()}
        if previous != snapshot():
            raise RuntimeError("Modbus inputs changed during the test")
        return results


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cli", type=Path, default=RUNTIME / "xl.exe")
    parser.add_argument("--packages", type=Path, default=RUNTIME / "extlibs")
    parser.add_argument("--filesystem-cli", action="store_true",
                        help="use source CLI without static VFS input reports, still check file hashes")
    args = parser.parse_args()
    print(json.dumps(check(args.cli.resolve(), args.packages.resolve(), args.filesystem_cli), sort_keys=True))
