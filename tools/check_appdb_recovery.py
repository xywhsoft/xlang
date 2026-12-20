"""Interrupt the dedicated appdb_recovery.xl test process and verify a fresh reopen."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import tempfile
import time
import uuid


def exercise(command, timeout=120):
    with tempfile.TemporaryDirectory(prefix="appdb-test-") as work:
        env = dict(os.environ, LOCALAPPDATA=work, APPDATA=work, HOME=work,
                   XDG_DATA_HOME=work, XDG_CACHE_HOME=work, XDG_CONFIG_HOME=work,
                   XL_TEST_APPDB_NAME="appdb-test-" + uuid.uuid4().hex)
        ready = Path(work, "ready")
        interrupted = []
        for phase in ("transaction", "restore"):
            env["XL_TEST_APPDB_PHASE"] = phase
            with subprocess.Popen(command, env=env, cwd=work, stdout=subprocess.PIPE,
                                  stderr=subprocess.STDOUT) as child:
                deadline = time.monotonic() + timeout
                try:
                    while not ready.exists() and child.poll() is None and time.monotonic() < deadline:
                        time.sleep(0.05)
                    if child.poll() is not None:
                        raise RuntimeError(child.communicate()[0].decode("utf8", "replace")[-1200:])
                    if not ready.exists() or ready.read_text(encoding="utf8") != phase:
                        raise RuntimeError(f"Missing {phase} checkpoint")
                    if not any(Path(work).rglob("main.sqlite3-wal")):
                        raise RuntimeError("WAL is not in the isolated application directory")
                    interrupted.append(phase)
                finally:
                    # This child alone owns the active test connection.
                    if child.poll() is None:
                        child.kill()
                    child.communicate(timeout=30)
                if not child.returncode:
                    raise RuntimeError("Child did not stop inside the operation")
            ready.unlink()
        env["XL_TEST_APPDB_PHASE"] = "reopen"
        result = subprocess.run(command, env=env, cwd=work, capture_output=True, timeout=timeout)
        if result.returncode or b"APPDB_RECOVERY_OK" not in result.stdout:
            raise RuntimeError((result.stdout + result.stderr).decode("utf8", "replace")[-1200:])
        return dict(passed=True, interrupted=interrupted, integrityCheck="ok", restored=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path, help="Compiled test/eco/appdb_recovery.xl")
    args = parser.parse_args()
    print(json.dumps(exercise([args.binary.resolve(strict=True)])))
