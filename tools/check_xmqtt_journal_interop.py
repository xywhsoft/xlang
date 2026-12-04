"""Check native/xlang journal interchange and process interruption at each append phase."""

import argparse
import json
import os
from pathlib import Path
import queue
import subprocess
import sys
from threading import Thread

from check_xjwt import binary_imports, run, sha256
from check_xmqtt_wire import PACKAGE


def interrupt_after(native, path, phase, out, env):
    with subprocess.Popen([str(native), "--crash", str(path), str(phase)], cwd=out, env=env,
                          stdout=subprocess.PIPE, stderr=subprocess.STDOUT, stdin=subprocess.PIPE,
                          text=True) as child:
        lines = queue.Queue()
        reader = Thread(target=lambda: lines.put(child.stdout.readline().strip()), daemon=True)
        reader.start()
        try:
            marker = lines.get(timeout=10)
            if marker != f"[BARRIER] {phase}" or child.poll() is not None:
                raise RuntimeError(f"phase {phase} did not stop at a live append barrier: {marker}")
        finally:
            if child.poll() is None:
                child.kill()
            child.wait(timeout=10)
            reader.join(timeout=10)
        if child.returncode == 0:
            raise RuntimeError("the interrupted process exited successfully")
        return {"barrier": marker, "exitCode": child.returncode}


def qualify(xl, native, oracle, out):
    out.mkdir(parents=True, exist_ok=False)
    env = dict(os.environ)
    env.pop("XLANG_PACKAGE_PATH", None)
    program = PACKAGE / "test/journal_interchange.xl"
    executable = out / ("journal-consumer.exe" if os.name == "nt" else "journal-consumer")
    inputs = out / "inputs.json"
    run([xl, "build", program, "--input-report", inputs, "-o", executable], out, env)
    data = json.loads(inputs.read_bytes())
    package = xl.parent / "extlibs/xmqtt"
    paths = {Path(item["path"]).resolve() for item in data["files"]}
    if not data["complete"] or data.get("XLANG_PACKAGE_PATH") or not {
        package / "native/journal.c", package / "src/journal.xl", package / "vendor/xmqtt.h"
    }.issubset(paths):
        raise ValueError("journal consumer did not use the staged native and language sources")
    imports = binary_imports(executable, out, env, run)
    if {"xl.dll", "xlc.dll", "libxl.so", "libxlc.so"}.intersection(name.lower() for name in imports):
        raise ValueError("standalone journal consumer still imports the language engine")

    def inspect(path):
        return json.loads(run([sys.executable, "-B", oracle, "--check", path], out, env))

    native_file, xlang_file, oracle_file = (out / f"{producer}.wal" for producer in ("native", "xlang", "oracle"))
    run([native, "--emit", native_file], out, env, "[PASS] native file journal")
    run([executable, "--emit", xlang_file], out, env, "xmqtt journal fixture written")
    run([sys.executable, "-B", oracle, "--emit", oracle_file], out, env)
    hashes = {path.name: sha256(path) for path in (native_file, xlang_file, oracle_file)}
    if len(set(hashes.values())) != 1 or inspect(xlang_file)["sequence"] != 2:
        raise ValueError("native/xlang/independent journal encodings differ")
    run([native, "--verify", xlang_file, "2"], out, env, "[RECOVERED] 2\n[PASS] native file journal")
    run([executable, "--check", native_file, "2"], out, env, "xmqtt journal recovered 2")
    run([xl, "run", program, "--", "--check", oracle_file, "2"], out, env, "xmqtt journal recovered 2")
    print("native C, xlang AOT and independent oracle files agree byte for byte", flush=True)

    phases = {}
    for phase in range(1, 8):
        path = out / f"interrupted-{phase}.wal"
        detail = interrupt_after(native, path, phase, out, env)
        before = inspect(path)
        sequence = before["sequence"]
        if (phase < 5 and sequence != 1) or (phase == 7 and sequence != 2):
            raise ValueError(f"inconsistent commit effect at phase {phase}: {before}")
        aot = run([executable, "--check", path, str(sequence)], out, env, f"xmqtt journal recovered {sequence}")
        native_result = run([native, "--verify", path, str(sequence)], out, env,
                            f"[RECOVERED] {sequence}\n[PASS] native file journal")
        after = inspect(path)
        if after != dict(before, uncommitted_suffix=0):
            raise ValueError(f"phase {phase} recovery changed a committed transaction: {after}")
        phases[str(phase)] = dict(detail, before=before, after=after, aot=aot, native=native_result)
        print(f"phase {phase}: interrupted live child, recovered {sequence}", flush=True)
    return {"compilerSha256": sha256(xl), "nativeSha256": sha256(native), "oracleSha256": sha256(oracle),
            "consumerSha256": sha256(executable), "consumerInputsSha256": sha256(inputs),
            "consumerImports": imports, "portableFiles": hashes, "interruptedPhases": phases}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for option in ("xl", "native", "oracle", "out"):
        parser.add_argument(f"--{option}", required=True, type=Path)
    args = parser.parse_args()
    try:
        out = args.out.resolve()
        result = qualify(args.xl.resolve(), args.native.resolve(), args.oracle.resolve(), out)
        report = out / "report.json"
        report.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
        print(report)
    except (OSError, RuntimeError, ValueError, subprocess.TimeoutExpired, queue.Empty) as error:
        parser.exit(1, f"journal interchange failed: {error}\n")


if __name__ == "__main__":
    main()
