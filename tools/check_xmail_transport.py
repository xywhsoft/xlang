"""Check absolute-deadline XMail links and a local exchange in JIT and standalone AOT."""

import argparse
from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import socket
import subprocess


ROOT = Path(__file__).resolve().parents[1]
FIXTURES = ROOT / "dev/extlibs/xrt-integration"
LOOKUP = FIXTURES / "xmail-transport-link-20261214"
LOOPBACK = FIXTURES / "xmail-transport-20261219"
DEADLINES = ("__xrtNetConnect", "__xrtNetStreamRecv", "__xrtNetStreamWait")


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def declarations(core, host):
    """Require a single matching SDK and compiler declaration for each private dependency."""
    rows = []
    for name in DEADLINES:
        pattern = re.compile(r"^XRT_API \S+ " + name + r"\([^;{}]+\);", re.M)
        native = pattern.findall(core)
        registered = pattern.findall(host)
        if (len(native) != 1 or len(registered) != 1 or "double iDeadline" not in native[0]
                or native[0].split() != registered[0].split()):
            raise ValueError(f"review absolute-deadline ABI for {name}")
        rows.append(native[0])
    return "\n".join(rows) + "\n"


def exchange(server):
    conn, _ = server.accept()
    with conn:
        conn.settimeout(30)
        conn.sendall(b"220 ready\r\n")
        command = b"EHLO test\r\n"
        received = bytearray()
        while len(received) < len(command):
            data = conn.recv(len(command) - len(received))
            if not data:
                raise ValueError("early client disconnect")
            received.extend(data)
        if received != command:
            raise ValueError(f"unexpected bytes {received!r}")
        conn.sendall(b"250 ok\r\n")
        conn.shutdown(socket.SHUT_WR)
        if conn.recv(1):
            raise ValueError("unexpected client data after greeting")
        return received.decode("ascii")


def run_case(xl, source, work, expect, timeout, server=None):
    work.mkdir()
    entry = source / "main.xl"
    env = dict(os.environ, XLANG_PACKAGE_PATH=str(source))
    result = {}

    def invoke(label, args):
        job = None
        with ThreadPoolExecutor(max_workers=1) as pool:
            if server and label != "build":
                job = pool.submit(exchange, server)
            try:
                run = subprocess.run(args, env=env, cwd=work, capture_output=True, timeout=timeout)
                (work / (label + ".log")).write_bytes(run.stdout + run.stderr)
                lines = run.stdout.decode("utf8", "replace").splitlines()
                if run.returncode or (label != "build" and lines != expect):
                    raise ValueError(f"{work.name}/{label} failed ({run.returncode}): "
                                     f"{(run.stdout + run.stderr)[-1200:]!r}")
                if label != "build":
                    result[label] = lines
                if job:
                    result[label + "Request"] = job.result()
            except BaseException:
                if job:
                    server.close()
                raise

    invoke("jit", [xl, "run", entry])
    image = work / ("probe.exe" if os.name == "nt" else "probe")
    inputs = work / "inputs.json"
    invoke("build", [xl, "build", entry, "--input-report", inputs, "-o", image])
    proof = json.loads(inputs.read_bytes())
    files = {Path(row["path"]).resolve(): row.get("sha256", "").lower() for row in proof["files"]}
    required = [entry, *(p for p in (source / "mailprobe").rglob("*") if p.is_file())]
    if not proof["complete"] or any(files.get(p) != sha(p) for p in required):
        raise ValueError(f"unverified standalone inputs for {work.name}")
    invoke("standalone", [image])
    return dict(result, inputsSha256=sha(inputs), imageSha256=sha(image))


def verify(xl, out, timeout):
    out.mkdir(parents=True, exist_ok=False)
    pin = json.loads((FIXTURES / "upstream.json").read_bytes())
    vendor = ROOT / "lib/bindings/xmail/vendor/xmail.h"
    if sha(vendor) != pin["products"]["xmail"]["implementationHeader"]["sha256"]:
        raise ValueError("xmail source differs from the locked upstream product")
    sdk = xl.parent / "include/xrt.h"
    host = ROOT / "src/common/xl6_xrt.h"
    decls = declarations(sdk.read_text(encoding="utf8"), host.read_text(encoding="utf8"))
    source = out / "source"
    shutil.copytree(LOOPBACK / "mailprobe", source / "mailprobe")
    (source / "mailprobe/vendor").mkdir()
    shutil.copyfile(vendor, source / "mailprobe/vendor/xmail.h")
    (source / "mailprobe/include/mail_deadlines.h").write_text(decls, encoding="utf8", newline="\n")
    report = dict(revision=pin["revision"], compilerSha256=sha(xl), sdkSha256=sha(sdk),
                  hostDeclarationsSha256=sha(host), sourceSha256=sha(vendor), runnerSha256=sha(Path(__file__)),
                  scope="Local plaintext transport fixture only. No protocol client or delivery credit.")
    report["lookup"] = run_case(xl, LOOKUP, out / "lookup", ["connect true", "receive true", "wait true"], timeout)
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as server:
        server.bind(("127.0.0.1", 0))
        server.listen(2)
        server.settimeout(timeout)
        template = (LOOPBACK / "main.xl.in").read_text(encoding="utf8")
        program = template.replace("@PORT@", str(server.getsockname()[1]))
        (source / "main.xl").write_text(program, encoding="utf8", newline="\n")
        report["loopback"] = run_case(xl, source, out / "loopback", ["transport 0"], timeout, server)
    target = out / "report.json"
    target.write_text(json.dumps(report, indent=2) + "\n", encoding="utf8", newline="\n")
    print("XMail transport JIT and standalone AOT passed", sha(target), flush=True)
    return report


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", required=True, type=Path)
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("--timeout", type=int, default=240)
    args = parser.parse_args()
    verify(args.xl.resolve(strict=True), args.out.resolve(), args.timeout)
