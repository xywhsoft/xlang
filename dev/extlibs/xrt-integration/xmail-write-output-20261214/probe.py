"""Probe XRT diagnostics and partial outputs without changing installed bindings."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys


ROOT = Path(__file__).resolve().parent


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def probe(xl, out):
    out.mkdir(parents=True)
    env = dict(os.environ)
    env.pop("XLANG_PACKAGE_PATH", None)
    package = xl.parent / "extlibs/xmail"
    inputs = ("check.py", "project.h", "pair.xl", "triple.xl")
    report = {"compilerSha256": sha(xl), "sources": {n: sha(ROOT / n) for n in inputs},
              "packageSha256": sha(package / "xlang.package.json"), "runs": {}}
    subprocess.run([sys.executable, ROOT / "check.py", "--xl", xl, "--out", out / "direct"],
                   env=env, check=True, cwd=out, timeout=540)
    report["directSha256"] = sha(out / "direct/report.json")
    for mode in ("static", "dynamic"):
        options = ["--native-linkage", mode, "--inc-path", ROOT, "--inc-path", package / "include"]
        for case in ("pair", "triple"):
            name = case + "-" + mode
            source = ROOT / (case + ".xl")
            proc = subprocess.run([xl, "run", source, *options], env=env, cwd=out, capture_output=True, timeout=120)
            log = out / (name + ".log")
            log.write_bytes(proc.stdout + proc.stderr)
            evidence = {"status": proc.returncode, "logSha256": sha(log)}
            report["runs"][name] = evidence
            if case == "triple":
                if proc.returncode == 0 or b"[sem] C value outputs accept only exact trivial C values" not in log.read_bytes():
                    raise RuntimeError(f"review ownership projection in {log}")
                continue
            if proc.returncode or proc.stdout.strip() != b"query and retry passed, short write raised without outputs":
                raise RuntimeError(f"review short-buffer output handling in {log}")
            generated = out / (name + ".c")
            subprocess.run([xl, "cgen", source, *options, "--emit", generated], env=env, cwd=out,
                           check=True, timeout=120)
            code = generated.read_text(encoding="utf8")
            # Every call must target both slots in one local. Match its reset
            # before leaving the foreign error scope, including the short case.
            calls = re.findall(r"\bprojectWrite\([^\n]*?, &(\w+)\.e0, &\1\.e1\);\s*"
                               r"if \(\w+\.failed \|\| xrtGetError\(\)\) \1 = \(\w+\)\{0\};", code)
            if len(calls) != 3:
                raise RuntimeError(f"review generated output handling in {generated}")
            evidence.update(guardedResets=len(calls), generatedSha256=sha(generated))
    (out / "report.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf8", newline="\n")
    print(out / "report.json")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", required=True, type=Path)
    parser.add_argument("--out", required=True, type=Path)
    args = parser.parse_args()
    probe(args.xl.resolve(), args.out.resolve())
