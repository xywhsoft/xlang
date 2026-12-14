"""Bound the exit of the Worker reply reproducer and its two controls."""

import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[3] / "tools"))
from check_xhttp_policy import artifacts
from check_xjwt import run, sha256


def check(xl, out, timeout):
    out.mkdir(parents=True)
    env = dict(os.environ)
    env.pop("XLANG_PACKAGE_PATH", None)
    source = (HERE / "worker.xl").read_text(encoding="utf-8")
    operation = "    auto item = xhttp.HttpReply.open(202)\n    item.close()\n"
    if source.count(operation) != 1 or source.count("    auto engine =") != 1:
        raise ValueError("update the control programs for the changed fixture")
    control = source.replace(operation, "")
    main = control.replace("    auto engine =", operation + "    auto engine =")
    providers = [artifacts(xl.parent / "extlibs" / name) for name in ("xhttp", "xhttp-server")]
    results = {}
    for name, text in (("control", control), ("main", main), ("worker", source)):
        path = out / (name + ".xl")
        path.write_text(text, encoding="utf-8", newline="\n")
        for mode in ("static", "dynamic"):
            for kind in ("jit", "standalone"):
                key = f"{name}-{mode}-{kind}"
                folder = out / key
                folder.mkdir()
                active = dict(env)
                if kind == "jit":
                    cmd = [xl, "run", path, "--native-linkage", mode]
                else:
                    image = folder / ("sample.exe" if os.name == "nt" else "sample")
                    run([xl, "build", path, "--native-linkage", mode, "-o", image], folder, env, timeout=300)
                    if mode == "dynamic":
                        for files in providers:
                            shutil.copy2(files["dynamic"], folder)
                        if os.name != "nt":
                            active["LD_LIBRARY_PATH"] = str(folder)
                    cmd = [image]
                log = folder / "output.log"
                with log.open("wb") as stream:
                    try:
                        code = subprocess.run(cmd, cwd=folder, env=active, timeout=timeout,
                                              stdout=stream, stderr=subprocess.STDOUT).returncode
                    except subprocess.TimeoutExpired:
                        code = "timeout"
                complete = log.read_bytes().strip() == b"worker and engine complete"
                results[key] = dict(exit=code, completed=complete, sourceSha256=sha256(path), logSha256=sha256(log))
                print(key, code, "completed" if complete else "incomplete", flush=True)
                (out / "report.json").write_text(json.dumps(results, indent=2) + "\n", encoding="utf-8")
    return all(row["exit"] == 0 and row["completed"] for row in results.values())


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--timeout", type=int, default=30)
    args = parser.parse_args()
    if args.timeout < 1:
        parser.error("use a positive timeout in seconds")
    if not check(args.xl.resolve(), args.out.resolve(), args.timeout):
        parser.exit(1, "At least one program failed to finish and exit successfully. See report.json.\n")
