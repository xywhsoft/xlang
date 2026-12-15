"""Reproduce and bound Redis Cluster callback cleanup with an installed candidate."""

import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess

from check_xhttp_policy import artifacts
from check_xjwt import run, sha256
from check_xredis import PACKAGE


CASE = PACKAGE / "test/cluster_client_worker.xl"
MARKER = "xredis managed Cluster worker rejected a synchronous call before admission"
CONTROL = "callback and engine shutdown observed"


def variants():
    source = CASE.read_text(encoding="utf8")
    start = source.index("    auto request = redis.ClusterClientRequest.allocate()")
    end = source.index("\nend\n", start)
    if MARKER not in source or "candidate.callSync(" not in source[start:end]:
        raise ValueError("update the control programs for the changed callback")
    allocate = "    auto request = redis.ClusterClientRequest.allocate()\n    request.close()\n"
    info = "    return candidate.info().Generation == 0"
    control = source[:start] + info + source[end:].replace(MARKER, CONTROL)
    main = control.replace("    auto progress =", allocate + "    auto progress =")
    worker = control.replace(info, allocate + info)
    if len(set((control, main, worker, source))) != 4:
        raise ValueError("missing control variant")
    return {"control": control, "main": main, "worker": worker, "sync": source}


def check(xl, out, timeout):
    out.mkdir(parents=True)
    env = dict(os.environ)
    env.pop("XLANG_PACKAGE_PATH", None)
    provider = artifacts(xl.parent / "extlibs/xredis")
    results = {}
    report = dict(compilerSha256=sha256(xl), testSha256=sha256(CASE), harnessSha256=sha256(Path(__file__)),
                  providers={k: sha256(v) for k, v in provider.items()}, timeoutSeconds=timeout, runs=results)
    for name, text in variants().items():
        source = out / (name + ".xl")
        source.write_text(text, encoding="utf8", newline="\n")
        for mode in ("static", "dynamic"):
            folder = out / f"{name}-{mode}"
            folder.mkdir()
            image = folder / ("check.exe" if os.name == "nt" else "check")
            inputs = folder / "inputs.json"
            run([xl, "build", source, "--native-linkage", mode, "--input-report", inputs, "-o", image],
                folder, env, timeout=300)
            proof = json.loads(inputs.read_bytes())
            recorded = {f["sha256"] for f in proof["files"]}
            if (not proof["complete"] or proof.get("XLANG_PACKAGE_PATH") or proof["artifact"]["sha256"] != sha256(image)
                    or not {sha256(source), report["providers"][mode]}.issubset(recorded)):
                raise ValueError("cannot verify worker reproducer inputs")
            standalone = dict(env)
            if mode == "dynamic":
                shutil.copy2(provider[mode], folder)
                if os.name != "nt":
                    standalone["LD_LIBRARY_PATH"] = str(folder)
            for kind, command, active in (("jit", [xl, "run", source, "--native-linkage", mode], env),
                                          ("aot", [image], standalone)):
                key = f"{name}-{mode}-{kind}"
                log = folder / (kind + ".log")
                # Keep the last line even when POSIX stdout would be block buffered until exit.
                if os.name != "nt" and shutil.which("stdbuf"):
                    command = ["stdbuf", "-oL", *command]
                with log.open("wb") as stream:
                    try:
                        code = subprocess.run(command, env=active, cwd=folder, timeout=timeout, stdout=stream,
                                              stderr=subprocess.STDOUT).returncode
                    except subprocess.TimeoutExpired:
                        code = "timeout"
                expected = MARKER if name == "sync" else CONTROL
                complete = log.read_bytes().strip() == expected.encode()
                results[key] = dict(exit=code, completed=complete, logSha256=sha256(log), sourceSha256=sha256(source),
                                    inputsSha256=sha256(inputs), imageSha256=sha256(image))
                print(key, code, "completed" if complete else "incomplete", flush=True)
                (out / "report.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf8", newline="\n")
    return all(row["exit"] == 0 and row["completed"] for row in results.values())


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--timeout", type=int, default=30)
    args = parser.parse_args()
    if args.timeout < 1:
        parser.error("use a positive timeout in seconds")
    if not check(args.xl.resolve(strict=True), args.out.resolve(), args.timeout):
        parser.exit(1, "At least one program failed to complete and exit successfully. See report.json.\n")
