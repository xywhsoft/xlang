"""Build once, run an isolated loopback server, and remove only this run's files."""
from contextlib import contextmanager
from pathlib import Path
import json
import os
import queue
import re
import subprocess
import sys
import tempfile
import threading

HERE = Path(__file__).resolve().parent
HIDDEN = getattr(subprocess, "CREATE_NO_WINDOW", 0)


def invoke(*args, cwd):
    result = subprocess.run([str(arg) for arg in args], cwd=cwd, timeout=420,
                            creationflags=HIDDEN, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    text = result.stdout.decode("utf-8", errors="replace")
    if result.returncode:
        raise RuntimeError(f"{args[0]} failed ({result.returncode}): {text[-1800:]}")
    return text


@contextmanager
def running(exe, protocol, filename):
    child = subprocess.Popen([exe, "serve", "0", filename], cwd=exe.parent, creationflags=HIDDEN,
                             stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    port = queue.Queue()
    lines = []

    def watch():
        for raw in child.stdout:
            line = raw.decode("utf8", errors="replace").strip()
            lines.append(line)
            match = re.fullmatch(protocol + r"://127\.0\.0\.1:(\d+)", line)
            if match:
                port.put(int(match[1]))
        port.put(None)

    reader = threading.Thread(target=watch, daemon=True)
    reader.start()
    try:
        number = port.get(timeout=90)
        if not number:
            raise RuntimeError("No listening port")
        yield number
    except Exception:
        print("\n".join(lines[-12:]), flush=True)
        raise
    finally:
        if child.poll() is None:
            child.terminate()
        try:
            child.wait(timeout=10)
        except subprocess.TimeoutExpired:
            child.kill()
            child.wait()
        reader.join(timeout=10)
        child.stdout.close()


def run_test(name, test):
    if not __debug__:
        raise RuntimeError("Run with assertions enabled")
    xl = Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else HERE.parents[1] / "release/win_x64/xl.exe"
    with tempfile.TemporaryDirectory(prefix=f"showcase-{name}-") as folder:
        work = Path(folder).resolve()
        exe = work / (name + (".exe" if os.name == "nt" else ""))
        invoke(xl, "build", HERE / name / (name + ".xlp"), "-o", exe, cwd=work)
        test(exe, work)


def encode(data):
    return json.dumps(data, ensure_ascii=False, separators=(",", ":")).encode("utf8")
