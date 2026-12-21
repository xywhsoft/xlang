"""Run reviewed offline and loopback examples per staged XRT package as JIT and standalone AOT."""

import argparse
from concurrent.futures import ThreadPoolExecutor
import json
import os
from pathlib import Path
import subprocess

from check_xrt_package_inputs import digest, member
from xrt_example_practice import exercises


# Repository examples only. Keep this explicit: other examples can require
# external services, credentials or application-specific input files.
CASES = {
    "xacme": ("registry", "5\nali\ncf\ntencent\naws\nhuawei"),
    "xcron": ("wake_scheduler", "woken 0"),
    "xhttp": ("apply_byte_range", "206 Content-Range bytes 3-9/10"),
    "xhttp-client": ("get_over_loopback", "200 hello"),
    "xhttp-policy": ("find_uncached_bytes", "request bytes 0 1\nrequest bytes 5 9"),
    "xhttp-server": ("route_pattern", "lee a%2Fb/c"),
    "ximap": ("capabilities", "IMAP4rev1\nIDLE\nMOVE"),
    "xjwt": ("require_issuer_and_audience", "example-service"),
    "xllm": ("client_defaults", "1800000 65536\n5000 512"),
    "xllm-session": ("borrow_messages", "2 今天"),
    "xmail": ("build_message", "message bytes 23"),
    "xmqtt": ("measure_a_split_header", "more\n131"),
    "xoauth2": ("select_provider", "GitHub authorization URL prepared locally"),
    "xpop3": ("mailbox_size", "12 4096"),
    "xredis": ("client_ping", "PING -> PONG"),
    "xrpc": ("decode_requests", "call \"add\" id 42\nnotification \"log\""),
    "xrudp": ("ack_ranges", "ranges before 2\nmerged 5 7\nlargest at 101"),
    "xsmtp": ("reply_line", "250 4 5"),
    "xssh": ("packet_dimensions", "8 12 16"),
    "xtp": ("array", "true 3"),
    "xwork": ("batch_resource", "books.txt 1"),
    "xws": ("configure_connection", "client 65536 16384 5000"),
    "xws-client": ("connect_over_loopback", "101 tea"),
    "xws-group": ("group_lifecycle", "0 0 true"),
    "xws-server": ("configure_server", "1 true"),
}


def run_samples(stage, out, jobs, *, timeout=240, packages=None, practice=False):
    if jobs < 1 or timeout < 1:
        raise ValueError("jobs and timeout must be positive")
    selection = list(CASES if packages is None else packages)
    if not selection or len(set(selection)) != len(selection) or not set(selection) <= CASES.keys():
        raise ValueError("select one or more distinct XRT package names")
    cases_to_run = []
    for name in selection:
        stem, expected = CASES[name]
        cases_to_run.append((name, stem, expected))
        if practice:
            for extra, _, expected in exercises(name, stem):
                cases_to_run.append((name, extra, expected))
    checks = json.loads((stage / "report.json").read_bytes())
    if checks["passed"] != checks["total"] or CASES.keys() != checks["packages"].keys():
        raise ValueError("stage all XRT packages with check_xrt_examples.py first")
    windows = os.name == "nt"
    runtime = stage / ("win_x64" if windows else "linux_x64")
    xl = runtime / ("xl.exe" if windows else "xl")
    for name, key in checks["toolchain"].items():
        if digest(runtime / name) != key:
            raise ValueError(f"compiler changed after staging: {name}")
    if "extlibsSha256" in checks:
        from eco_packages import digest as tree_hash
        if tree_hash(runtime / "extlibs") != checks["extlibsSha256"]:
            raise ValueError("installed XRT packages changed after xl check")
    env = dict(os.environ)
    env.pop("XLANG_SDK_ROOT", None)
    env.pop("XLANG_PACKAGE_PATH", None)
    out.mkdir(parents=True, exist_ok=False)

    def invoke(command, directory):
        result = subprocess.run(command, cwd=directory, env=env, timeout=timeout, capture_output=True)
        if result.returncode:
            raise ValueError(f"exit {result.returncode}: " + (result.stdout + result.stderr).decode("utf8", "replace")[-1200:])
        return result.stdout.decode("utf8").replace("\r\n", "\n").strip()

    def test(item):
        name, stem, expected = item
        key = f"{name}/{stem}" if practice else name
        package = runtime / "extlibs" / name
        lesson = package / "examples" / f"{stem}.xl"
        work = out / key
        work.mkdir(parents=True)
        inputs = work / "inputs.json"
        image = work / ("example.exe" if windows else "example")
        row = dict(example=stem)
        try:
            entry = checks["examples"].get(lesson.relative_to(runtime).as_posix())
            if not entry or entry.get("role", "program") != "program":
                raise ValueError(f"no checked example program for {stem}")
            manifest = package / "xlang.package.json"
            if digest(lesson) != entry["sha256"] or digest(manifest) != checks["packages"][name]["manifestSha256"]:
                raise ValueError("input changed after staging")
            row["jit"] = invoke([xl, "run", lesson], work)
            if row["jit"] != expected:
                raise ValueError(f"unexpected JIT result: {row['jit']}")
            invoke([xl, "build", lesson, "--input-report", inputs, "-o", image], work)
            proof = json.loads(inputs.read_bytes())
            recorded = {Path(f["path"]).resolve(): f.get("sha256", "").lower() for f in proof["files"]}
            if (not proof["complete"] or proof.get("XLANG_PACKAGE_PATH")
                    or any(recorded.get(p) != digest(p) for p in (lesson, manifest))):
                raise ValueError("expected the installed package and example")
            static = checks["packages"][name].get("static")
            if static:
                archive = member(package, static["file"])
                if recorded.get(archive.resolve()) != static["sha256"] or digest(archive) != static["sha256"]:
                    raise ValueError(f"{name} did not link the installed static archive")
                row["archiveSha256"] = static["sha256"]
            row.update(inputSha256=digest(inputs), imageSha256=digest(image))
            row["aot"] = invoke([image], work)
            if row["aot"] != expected:
                raise ValueError(f"unexpected standalone result: {row['aot']}")
        except (ValueError, OSError, subprocess.TimeoutExpired) as error:
            row["error"] = str(error)
        print(key, row.get("error", "JIT + AOT passed"), flush=True)
        return key, row

    with ThreadPoolExecutor(jobs) as pool:
        cases = dict(pool.map(test, cases_to_run))
    passed = sum("error" not in row for row in cases.values())
    result = dict(stagingSha256=digest(stage / "report.json"), revision=checks["revision"],
                  cases=cases, passed=passed, total=len(cases),
                  timeoutSeconds=timeout, allPackages=set(selection) == CASES.keys())
    if practice:
        result.update(practice=True, packageCount=len(selection))
    (out / "report.json").write_text(json.dumps(result, ensure_ascii=False, indent=2) + "\n", encoding="utf8")
    unit = "programs" if practice else "packages"
    print(f"{passed}/{len(cases)} {unit} passed JIT and standalone AOT")
    return passed == len(cases)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--stage", type=Path, required=True, help="output of check_xrt_examples.py")
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--jobs", type=int, default=3)
    parser.add_argument("--practice", action="store_true",
                        help="also run the two guided exercises in each selected package")
    parser.add_argument("--package", action="append", choices=sorted(CASES), dest="packages",
                        help="rerun only this package from the full stage, repeat for more packages")
    parser.add_argument("--timeout", type=int, default=240, help="seconds per command (default 240)")
    args = parser.parse_args()
    if args.jobs < 1 or args.timeout < 1:
        parser.error("--jobs and --timeout must be positive")
    if args.packages and len(set(args.packages)) != len(args.packages):
        parser.error("duplicate --package")
    ok = run_samples(args.stage.resolve(), args.out.resolve(), args.jobs,
                     timeout=args.timeout, packages=args.packages, practice=args.practice)
    raise SystemExit(0 if ok else 1)
