"""Compare the previous redis lessons, loopback tests and RESP2 oracle with xredis."""

import argparse
import json
import os
from pathlib import Path
import re
import sys

from check_xjwt import ROOT, binary_imports, run, sha256
from check_xhttp_native import ENGINE_NAMES
from check_xredis import PACKAGE


CASES = {
    "boundaries": "redis boundaries: ok",
    "allocations": "redis allocation: PASS",
    "aot_core": "",
    "command_loopback": "redis command loopback: ok",
    "preflight_repro": "redis preflight: ok",
    "reuse_loopback": "redis reuse loopback: 500",
}
LESSONS = {
    "01_encode_ping": "PING encoded",
    "02_decode_integer": "7",
    "03_distinguish_empty_and_null_bulk": "true\ntrue",
    "04_echo_binary_bytes_on_loopback": "4100ff",
}


def oracle(xl, legacy, out):
    # The reference parser lives in the original test kit. Exercise both
    # single-buffer and incrementally relocated reads from the new package.
    source = PACKAGE / "test/compat_oracle.c"
    script = legacy / "test/resp_oracle.py"
    image = out / ("oracle.exe" if os.name == "nt" else "oracle")
    artifact = json.loads((PACKAGE / "xlang.package.json").read_bytes())["artifact"]
    flags = ["-D" + name for name in artifact["xrtModules"] if name not in {
        "XRT_MODULE_VALUE_CONTAINER", "XRT_MODULE_UNICODE", "XRT_MODULE_BUFFER"}]
    links = ["-lws2_32", "-ladvapi32", "-lbcrypt", "-liphlpapi"] if os.name == "nt" else ["-pthread"]
    run(["gcc", "-std=gnu11", "-O1", "-Wextra", "-Wall", "-Werror", "-I", xl.parent / "include",
         "-I", PACKAGE / "include", "-I", PACKAGE / "native", *flags, source, *links, "-lm", "-o", image],
        out, os.environ, timeout=540)
    result = run([sys.executable, "-B", script, "--cli", image], out, os.environ, timeout=540)
    if not re.fullmatch(r"redis independent RESP: \d+ frames, \d+ prefixes, 3 negative controls PASS", result):
        raise ValueError(result)
    print(result, flush=True)
    return dict(script=sha256(script), source=sha256(source), image=sha256(image), result=result)


def compare(xl, legacy, out):
    if legacy.name != "redis" or json.loads((legacy / "xlang.package.json").read_bytes())["name"] != "redis":
        raise ValueError("select the previous redis package directory")
    out.mkdir(parents=True)
    report = {"compiler": sha256(xl), "oracle": oracle(xl, legacy, out), "cases": {}}
    lessons = ROOT / "examples/learn/extlibs/redis"
    for name, expected in {**CASES, **LESSONS}.items():
        original = (legacy / "test" if name in CASES else lessons) / (name + ".xl")
        text = original.read_text(encoding="utf8")
        expected_import = "import redis" if name in CASES else "import xredis as redis"
        if re.findall(r"(?m)^import (?:redis|xredis)\b.*$", text) != [expected_import]:
            raise ValueError(f"review Redis import in {original}")
        results = {}
        for owner in (legacy, PACKAGE):
            folder = out / name / owner.name
            folder.mkdir(parents=True)
            source = folder / original.name
            target = "import redis" if owner == legacy else "import xredis as redis"
            source.write_bytes(text.replace(expected_import + "\n", target + "\n", 1).encode())
            env = dict(os.environ, XLANG_PACKAGE_PATH=str(owner.parent))
            run([xl, "run", source], folder, env, expected, timeout=540)
            image = folder / ("check.exe" if os.name == "nt" else "check")
            inputs = folder / "inputs.json"
            run([xl, "build", source, "--input-report", inputs, "-o", image], folder, env, timeout=540)
            proof = json.loads(inputs.read_bytes())
            paths = {Path(row["path"]).resolve(): row.get("sha256", "").lower() for row in proof["files"]}
            artifact = json.loads((owner / "xlang.package.json").read_bytes())["artifact"]
            required = [source, *(owner / path for path in artifact["xlSources"] + artifact["cSources"])]
            if (not proof["complete"] or Path(proof["XLANG_PACKAGE_PATH"]) != owner.parent
                    or any(paths.get(p) != sha256(p) for p in required)):
                raise ValueError(f"unexpected compiler inputs for {source}")
            imports = binary_imports(image, folder, env, run)
            if ENGINE_NAMES.intersection(item.lower() for item in imports):
                raise ValueError(f"unexpected standalone dependencies for {source}")
            env.pop("XLANG_PACKAGE_PATH")
            run([image], folder, env, expected, timeout=540)
            results[owner.name] = dict(source=sha256(source), inputs=sha256(inputs), image=sha256(image),
                                       imports=imports, expected=expected)
        report["cases"][name] = results
        print(name, "legacy and migrated JIT + standalone passed", flush=True)
    (out / "report.json").write_bytes((json.dumps(report, indent=2) + "\n").encode())


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("xl", "legacy", "out"):
        parser.add_argument("--" + name, type=Path, required=True)
    args = parser.parse_args()
    compare(args.xl.resolve(), args.legacy.resolve(), args.out.resolve())


if __name__ == "__main__":
    main()
