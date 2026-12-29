"""Run the upstream model suites with the actual Core SDK in isolated directories.

The built-in loopback and allocator fault tests require private helpers. They
run only in the GCC test executables, never through an expanded host ABI.
"""

import argparse
import json
import os
from pathlib import Path
import re
import shutil

from check_xjwt import run, sha256
from check_xllm_host import BASELINE, BINDINGS, PRODUCTS
from snapshot_xrt_extlibs import read_blobs
from stage_xjwt_dynamic import write_text


def fixtures():
    paths = ["include/xrt/detail/wait.h", "extlibs/xllm-session/tests/persistence_numeric_cases.h"]
    paths.extend(f"extlibs/xllm-session/tests/fixtures/{kind}-v{version}.{suffix}"
                 for kind, suffix in (("journal", "jsonl"), ("snapshot", "json")) for version in (1, 2))
    paths.extend("extlibs/xllm/tests/fixtures/" + key + ".h"
                 for key in ("xllm_provider_golden", "xllm_tls_ca_identity", "xllm_tls_identity"))
    for name in PRODUCTS:
        key = name.replace("-", "_")
        paths.extend([f"single/extlibs/{name}.h", f"extlibs/{name}/include/{name}/features.h",
                      f"extlibs/{name}/src/internal/{key}_internal.h",
                      f"extlibs/{name}/tests/test_{key}.c", f"extlibs/{name}/tests/test_{key}_mdo.inc",
                      f"extlibs/{name}/tests/single/test_single_{key}.c",
                      f"extlibs/{name}/tests/single/test_single_{key}_mdo.c"])
    return paths


def prepare_work(out, case):
    work = out / "runs" / case / "work"
    work.mkdir(parents=True)
    # The upstream session suite writes tests/tmp_xllm_* before it
    # creates its own out/ tree. Keep these relative paths per run.
    if case == "test_single_xllm_session":
        (work / "tests").mkdir()
    return work


def check(xrt, sdk, out):
    lock = json.loads(BASELINE.read_bytes())
    revision = lock["revision"]
    out.mkdir(parents=True)
    src = out / "upstream"
    for path, data in read_blobs(xrt, revision, fixtures()).items():
        f = src / path
        f.parent.mkdir(parents=True, exist_ok=True)
        f.write_bytes(data)
    shutil.copyfile(sdk / "xrt.h", src / "single/xrt.h")
    files = {key: sha256(src / key) for key in [*fixtures(), "single/xrt.h"]}
    for name in PRODUCTS:
        f = f"single/extlibs/{name}.h"
        if (files[f] != lock["products"][name]["implementationHeader"]["sha256"]
                or files[f] != sha256(BINDINGS / name / f"vendor/{name}.h")):
            raise ValueError(f"stale {name} fixture")
    windows = os.name == "nt"
    flags = ["gcc", "-std=gnu11", "-O1", "-Wall", "-Wextra", "-Werror", "-DXLLM_MODULE_ALL",
             "-DXLLM_SESSION_MODULE_ALL", "-I", src / "include", "-I", src / "extlibs/xllm/include",
             "-I", src / "extlibs/xllm-session/include"]
    libs = (["-lws2_32", "-lbcrypt", "-lcrypt32", "-liphlpapi", "-lshell32", "-lole32", "-ladvapi32", "-luserenv"]
            if windows else ["-pthread", "-ldl", "-lm"])
    env = dict(os.environ)
    results = {}
    for product in PRODUCTS:
        key = product.replace("-", "_")
        for suffix in ("", "_mdo"):
            test = f"test_single_{key}{suffix}"
            source = src / f"extlibs/{product}/tests/single/{test}.c"
            image = out / (test + (".exe" if windows else ""))
            run([*flags, source, *libs, "-o", image], out, env, timeout=600)
            scenarios = [""]
            if suffix:
                scenarios = (["", "--oom-public-mutators", "--oom-public-client", "--oom-adapters"]
                             if product == "xllm" else ["--full", "--faults"])
            for option in scenarios:
                case = test + option
                work = prepare_work(out, case)
                if product == "xllm-session" and suffix:
                    data = "extlibs/xllm-session/tests/fixtures"
                    shutil.copytree(src / data, work / data)
                    if any(sha256(work / path) != files[path] for path in files if path.startswith(data + "/")):
                        raise ValueError("stale migration fixture")
                text = run([image, *([option] if option else [])], work, env, timeout=600)
                if not text.endswith("PASS (0 failures)") or re.search(r"\bFAIL\b", text):
                    raise ValueError(f"unexpected {case} result: {text[-300:]}")
                log = work.parent / "stdout.txt"
                write_text(log, text + "\n")
                results[case] = dict(image=image.name, imageSha256=sha256(image), stdoutSha256=sha256(log),
                                     passes=len(re.findall(r"\bPASS\s*$", text, re.M)), result=text.splitlines()[-1])
                print(case, results[case]["result"], flush=True)
    if (sha256(sdk / "xrt.h") != files["single/xrt.h"]
            or any(sha256(src / key) != digest for key, digest in files.items())):
        raise ValueError("model test input changed during execution")
    report = dict(revision=revision, inputs=files, compiler=run(["gcc", "--version"], out, env).splitlines()[0],
                  cases=results, harnessSha256=sha256(Path(__file__)))
    write_text(out / "report.json", json.dumps(report, indent=2) + "\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ("xrt", "sdk", "out"):
        parser.add_argument("--" + key, type=Path, required=True)
    args = parser.parse_args()
    check(args.xrt.resolve(), args.sdk.resolve(), args.out.resolve())
