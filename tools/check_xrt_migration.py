"""Run migrated HTTP ownership and Redis loopback contracts against source packages."""

import argparse
from collections import Counter
import json
import os
from pathlib import Path
import re
from tempfile import TemporaryDirectory

from check_xjwt import ROOT, binary_imports, run, sha256


BYTES = {
    "xl6XhttpHeadersBuild": 2, "xl6XhttpCookieBuild": 1, "xl6XhttpSetCookieBuild": 1,
    "xl6XhttpMediaTypeBuild": 1, "xl6XhttpFormDecodeNew": 1, "recordHeaders": 1,
}
TEXT = {
    "xl6XhttpQueryParamsBuild": 1, "xl6XhttpFormEncodeText": 2,
    "xl6XhttpFormEncodeNew": 2, "recordParams": 1,
}
REDIS = ROOT / "test/cases/xlir_extlib_redis_current_tcp.xl"
FIXTURES = ROOT / "lib/bindings/xhttp/test"


def check_transfers(code):
    """Check each call independently, including the failure scope and the returned length."""
    lines = [line.strip() for line in code.splitlines()]
    calls = Counter()
    for i, line in enumerate(lines):
        match = re.match(r"int native_status = (\w+)\(", line)
        if not match or (match[1] not in BYTES and match[1] not in TEXT):
            continue
        name = match[1]
        calls[name] += 1
        if not line.endswith(", &native_raw.e0, &native_raw.e1);") or i + 2 >= len(lines):
            raise ValueError(f"{name} missing output parameters")
        status, transfer = lines[i + 1:i + 3]
        scope = re.fullmatch(
            r'if \(native_status != 0\) \{ if \(!(fs\d+)\.failed && !xrtGetError\(\)\) '
            rf'xl6ForeignStatusFailureV1\(native_status, "{name}"\); '
            r'xl6ErrorScopeCaptureFailure\(&\1\); \}', status)
        if not scope:
            raise ValueError(f"{name} missing status check")
        fs = scope[1]
        args = rf"native_raw\.e0,\(uint64_t\)native_raw\.e1,!{fs}\.failed"
        if name in BYTES:
            pattern = rf"v\d+=xl6COutputBytesTakeV1\({args} && !xrtGetError\(\)\);"
        else:
            pattern = (rf"if\(!xl6COutputTextTakeTrustedUtf8V1\({args},&v\d+\)\)"
                       rf"xl6ErrorScopeCaptureFailure\(&{fs}\);")
        if not re.fullmatch(pattern, transfer):
            raise ValueError(f"{name} must adopt its original buffer and length")
    if calls != {**BYTES, **TEXT}:
        raise ValueError(f"unexpected ownership sites {calls}")
    return dict(calls)


def check_inputs(report, package, fixtures, override, sdk):
    """Reject legacy fallback and a mix of package sources from different installs."""
    search = report.get("XLANG_PACKAGE_PATH")
    if not report["complete"] or (Path(search).resolve() if search else None) != override:
        raise ValueError("incomplete input report or unexpected package search path")
    manifest = package / "xlang.package.json"
    spec = json.loads(manifest.read_bytes())
    files = spec["artifact"]
    if spec["name"] != package.name or files["kind"] != "source":
        raise ValueError(f"expected a source package at {package}")
    sources = [package / k for k in files["xlSources"] + files["cSources"]]
    if not all(p.resolve().is_relative_to(package) for p in sources):
        raise ValueError("source path outside package")
    required = {manifest, *sources, *fixtures, package / "vendor" / (package.name + ".h")}
    seen = set()
    for item in report["files"]:
        p = Path(item["path"]).resolve()
        if p.suffix.lower() not in (".xl", ".c", ".inc", ".json", ".h"):
            continue
        # Linux reports the compiler's bundled runtime and libc headers alongside the package.
        system_header = os.name == "posix" and p.is_relative_to("/usr/include")
        header = p.suffix in (".inc", ".h") and (system_header or p.is_relative_to(package) or p.is_relative_to(sdk))
        if p in seen or (p not in required and not header):
            raise ValueError(f"unexpected input {p}")
        if sha256(p) != item["sha256"].lower():
            raise ValueError(f"input changed {p}")
        seen.add(p)
    if required - seen:
        raise ValueError(f"missing inputs {required - seen}")
    return len(seen)


def migrate_redis(text):
    imports = re.findall(r"(?m)^import (?:redis|xredis)\b.*$", text)
    if (imports not in (["import redis"], ["import xredis as redis"])
            or not text.startswith(imports[0] + "\n")):
        raise ValueError("review the Redis fixture before migrating its import")
    return text.replace("import redis\n", "import xredis as redis\n", 1)


def verify(xl, out, packages=None, timeout=240):
    env = dict(os.environ)
    env.pop("XLANG_PACKAGE_PATH", None)
    env.pop("XLANG_SDK_ROOT", None)
    if packages:
        env["XLANG_PACKAGE_PATH"] = str(packages)
    root = packages or xl.parent / "extlibs"
    out.mkdir(parents=True, exist_ok=False)
    result = dict(compilerSha256=sha256(xl), redisSourceSha256=sha256(REDIS), cases={})
    http = ROOT / "test/xrt/http_output.xl"

    def execute(command, cwd, environment, expected=None):
        return run(command, cwd, environment, expected, timeout=timeout)

    def test(source, name, expected, peer=None):
        with TemporaryDirectory(dir=out.resolve(), prefix=f"{source.stem}-") as scratch:
            work = Path(scratch)
            tmp = work / "tmp"
            tmp.mkdir()
            active = dict(env, TEMP=str(tmp), TMP=str(tmp), TMPDIR=str(tmp))
            if source == REDIS:
                source = work / "redis.xl"
                source.write_text(migrate_redis(REDIS.read_text(encoding="utf8")), encoding="utf8", newline="\n")
            exercise(work, active, source, name, expected, peer)

    def exercise(work, env, source, name, expected, peer):
        package = root / name
        image = work / ("check.exe" if os.name == "nt" else "check")
        inputs = work / "inputs.json"
        args = [source]
        fixtures = [source]
        if peer:
            fixtures.append(peer)
            if peer.suffix == ".c":
                args.append(peer)
                fixtures.append(peer.with_suffix(".h"))
            args.extend(["--inc-path", peer.parent, "--inc-path", package / "include"])
        row = dict(package=name, sourceSha256=sha256(source), manifestSha256=sha256(package / "xlang.package.json"))
        if source == http:
            emitted = work / "output.c"
            execute([xl, "cgen", *args, "--emit", emitted], work, env)
            row["transfers"] = check_transfers(emitted.read_text(encoding="utf8"))
            row["generatedSha256"] = sha256(emitted)
        row["jit"] = execute([xl, "run", *args], work, env, expected)
        execute([xl, "build", *args, "--input-report", inputs, "-o", image], work, env)
        row["inputs"] = check_inputs(json.loads(inputs.read_bytes()), package, fixtures, packages,
                                     xl.parent / "include")
        imports = binary_imports(image, work, env, execute)
        if not imports or {"xl.dll", "xlc.dll", "libxl.so", "libxlc.so"} & {k.lower() for k in imports}:
            raise ValueError(f"unexpected standalone imports {imports}")
        row.update(imports=imports, imageSha256=sha256(image), inputsSha256=sha256(inputs))
        row["aot"] = execute([image], work, env, expected)
        result["cases"][source.stem] = row
        print(source.stem, "JIT + standalone passed", flush=True)

    test(http, "xhttp", "XHTTP owned output passed", http.with_name("http_output_peer.h"))
    test(REDIS, "xredis", "Redis current TCP: fragments/NUL, logical error, connection reuse and deadline")
    test(FIXTURES / "body_text_owned.xl", "xhttp", "xhttp owned text released", FIXTURES / "body_text_peer.c")
    test(FIXTURES / "request_text_owned.xl", "xhttp", "xhttp request temporary text released",
         FIXTURES / "body_text_peer.c")
    (out / "report.json").write_text(json.dumps(result, indent=2) + "\n", encoding="utf8")
    return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True,
                        help="new report directory, build files are removed after each case")
    parser.add_argument("--packages", type=Path, help="override xl's adjacent extlibs directory")
    parser.add_argument("--timeout", type=int, default=240)
    options = parser.parse_args()
    verify(options.xl.resolve(), options.out.resolve(), options.packages.resolve() if options.packages else None,
           options.timeout)
