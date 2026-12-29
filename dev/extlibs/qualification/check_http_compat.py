"""Exercise the offline legacy HTTP packages with the same CLI in JIT and AOT modes."""

import argparse
from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
import os
from pathlib import Path
import subprocess
import tempfile


HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
RUNTIME = ROOT / ("release/win_x64" if os.name == "nt" else "release/linux_x64")
CLI = RUNTIME / ("xl.exe" if os.name == "nt" else "xl")
LIBRARIES = ("xl.dll", "xlc.dll") if os.name == "nt" else ("libxl.so", "libxlc.so")
CASES = {
    "xhttp.body": {
        "owners": "HTTP body owners ok",
        "xhttp_body_test": "xhttp.body package ok",
    },
    "xhttp.body_async": {"xhttp_body_async_test": "xhttp.body_async package ok"},
    "xhttp.body_codec": {"xhttp_body_codec_test": "xhttp.body_codec package ok"},
    "xhttp.body_decode": {"xhttp_body_decode_test": "xhttp.body_decode package ok"},
    "xhttp.body_file": {
        "boundaries": "xhttp.body_file boundaries ok",
        "xhttp_body_file_test": "xhttp.body_file package ok",
    },
    "xhttp.body_stream": {
        "owners": "HTTP stream owners ok",
        "xhttp_body_stream_test": "xhttp.body_stream package ok",
    },
    "xhttp.client": {
        "xhttp_client_request_test": "xhttp.client Request package ok",
        "xhttp_client_exchange_test": "xhttp.client HTTP/1 plan, exchange and response ok",
        "xhttp_client_transport_test": "xhttp.client HTTP, HTTPS, Future and Upgrade package ok",
    },
    "xhttp.form_data": {
        "boundaries": "HTTP form data binding boundaries: PASS",
        "xhttp_form_data_test": "xhttp.form_data package ok",
    },
    "xhttp.multipart": {
        "boundaries": "HTTP multipart binding boundaries: PASS",
        "xhttp_multipart_test": "xhttp.multipart package ok",
    },
    "xhttp.protocol": {
        "boundaries": "HTTP protocol binding boundaries: PASS",
        "owners": "HTTP protocol owners ok",
        "xhttp_protocol_cookie_test": "xhttp.protocol Cookie package ok",
        "xhttp_protocol_headers_test": "xhttp.protocol Headers package ok",
        "xhttp_protocol_mime_test": "xhttp.protocol MIME package ok",
    },
}
GLOBALS = HERE / "http_protocol_globals.xl"
JOINT = HERE / "http_joint.xl"
JOINT_PACKAGES = frozenset(CASES) - {"xhttp.client"}


def sha256(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def inputs(cli, packages, names, joint=False):
    result = {"cli": sha256(cli), "trees": {}}
    for dll in LIBRARIES:
        path = cli.parent / dll
        if path.is_file():
            result[dll] = sha256(path)
    if "xhttp.protocol" in names:
        result["protocolGlobals"] = sha256(GLOBALS)

    # Include transitive imports even when running a single package.
    pending = list(names)
    if joint:
        # Read-only dependency. Its dynamic and static providers own the shared symbols.
        result["joint"] = sha256(JOINT)
        pending.extend(sorted(JOINT_PACKAGES | {"xhttp"}))
    while pending:
        name = pending.pop()
        if name in result["trees"]:
            continue
        if name not in CASES and name != "xhttp":
            raise ValueError(f"unexpected dependency {name}")
        package = packages / name
        manifest = json.loads((package / "xlang.package.json").read_bytes())
        if manifest["name"] != name:
            raise ValueError(f"package name mismatch in {package}")
        pending.extend(dep["name"] for dep in manifest["dependencies"])
        paths = sorted(p.relative_to(package).as_posix() for p in package.rglob("*") if p.is_file())
        rows = "".join(f"{sha256(package / p)}  {p}\n" for p in paths)
        result["trees"][name] = hashlib.sha256(rows.encode()).hexdigest()
    return result


def cases(packages, names, joint=False):
    if joint:
        yield "http_joint", JOINT, "HTTP joint import: PASS"
    for name in names:
        directory = packages / name / "test"
        found = {p.stem for p in directory.glob("*.xl")}
        if found != set(CASES[name]):
            raise ValueError(f"{name} test inventory changed: {sorted(found ^ set(CASES[name]))}")
        for stem, output in CASES[name].items():
            yield name, directory / (stem + ".xl"), output
        if name == "xhttp.client":
            yield name, packages / name / "examples/loopback.xl", "200 hello"
        if name == "xhttp.body_file":
            yield name, packages / name / "examples/read_range.xl", "payload"
        if name == "xhttp.protocol":
            yield name, GLOBALS, "HTTP protocol global lifetime: PASS"


def run_case(item, cli, packages, base, *, validate_output=None):
    # Each build and both runs finish before their files are released, even on early return.
    with tempfile.TemporaryDirectory(prefix="http-case-", dir=base) as work:
        return run_in_directory(item, cli, packages, Path(work), validate_output)


def run_in_directory(item, cli, packages, directory, validate_output):
    name, source, expected = item
    key = name + "/" + source.stem
    exe = directory / ("test.exe" if os.name == "nt" else "test")
    env = dict(os.environ, XLANG_PACKAGE_PATH=str(packages), TMP=str(directory),
               TEMP=str(directory), TMPDIR=str(directory),
               PATH=str(cli.parent) + os.pathsep + os.environ.get("PATH", ""))
    steps = {}
    result = {"case": key, "sha256": sha256(source), "steps": steps, "passed": False}
    passed = True
    for stage, command in (
        ("check", [cli, "check", source]),
        ("jit", [cli, "run", source]),
        ("build", [cli, "build", source, "-o", exe]),
        ("exe", [exe]),
    ):
        # Give JIT and standalone separate fixture paths even if the first run fails.
        cwd = directory / ("run-" + stage)
        cwd.mkdir()
        try:
            proc = subprocess.run(command, cwd=cwd, env=env, timeout=240, capture_output=True,
                                  text=True, encoding="utf-8", errors="replace")
        except (subprocess.TimeoutExpired, OSError) as error:
            steps[stage] = {"exit": None, "error": str(error)[:800]}
            if stage != "jit":
                return result
            passed = False
            continue
        steps[stage] = {"exit": proc.returncode, "stdout": proc.stdout[:400], "stderr": proc.stderr[:800]}
        if proc.returncode or proc.stderr:
            if stage != "jit":
                return result
            passed = False
        if stage in ("jit", "exe"):
            matches = (proc.stdout == expected + "\n" if validate_output is None
                       else validate_output(proc.stdout, expected))
            if not matches:
                steps[stage]["expected"] = expected + "\n" if validate_output is None else expected
                passed = False
    result["passed"] = passed
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cli", type=Path, default=CLI)
    parser.add_argument("--packages", type=Path, default=RUNTIME / "extlibs")
    target = parser.add_mutually_exclusive_group()
    target.add_argument("--package", choices=CASES, action="append")
    target.add_argument("--joint", action="store_true", help="Only exercise modern and legacy imports together")
    parser.add_argument("--jobs", type=int, choices=(1, 2, 3, 4), default=1)
    parser.add_argument("--report", type=Path)
    args = parser.parse_args()
    cli, packages = args.cli.resolve(), args.packages.resolve()
    names = [] if args.joint else list(dict.fromkeys(args.package or CASES))
    joint = not args.package
    before = inputs(cli, packages, names, joint)
    with tempfile.TemporaryDirectory(prefix="compat-http-") as temp:
        def exercise(item):
            result = run_case(item, cli, packages, Path(temp))
            print("PASS" if result["passed"] else "FAIL", result["case"], flush=True)
            if not result["passed"]:
                print(json.dumps(result["steps"], ensure_ascii=False), flush=True)
            return result

        with ThreadPoolExecutor(args.jobs) as pool:
            results = list(pool.map(exercise, cases(packages, names, joint)))
    stable = before == inputs(cli, packages, names, joint)
    report = {"inputs": before, "inputsUnchanged": stable, "results": results}
    if args.report:
        args.report.write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    if not stable:
        raise RuntimeError("Compiler or package inputs changed during verification")
    return int(any(not r["passed"] for r in results))


if __name__ == "__main__":
    raise SystemExit(main())
