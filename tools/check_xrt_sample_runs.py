"""Run reviewed offline and loopback examples per staged XRT package as JIT and standalone AOT."""

import argparse
from concurrent.futures import ThreadPoolExecutor
import json
import os
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory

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


def account_fixture(work, xl, invoke, env):
    # Override both account inputs. Never read a configured store or use a real account.
    store = work / "sample-store"
    store.mkdir()
    local = dict(env, XACME_STORE_ROOT=str(store), XACME_DIRECTORY="https://ca.example.test/directory")
    prepare = work / "prepare.xl"
    prepare.write_text('''import xacme

func main(...) as int
    string root = env.get("XACME_STORE_ROOT") ?? ""
    string directory = env.get("XACME_DIRECTORY") ?? ""
    assert root != "" and directory == "https://ca.example.test/directory"
    assert xacme.Store.SaveAccount(root, directory, "sample A")
    return 0
end
''', encoding="utf8")
    invoke([xl, "run", prepare], work, local)
    return local


def verify_example_inputs(root, lesson, recorded):
    """Match every local helper, including imports through other packages."""
    from xrt_example_guide import local_imports, walk_sources

    expected = set(walk_sources(lesson.resolve(), lambda path: local_imports(path, root)))
    found = set()
    for path in recorded:
        if path.suffix.lower() != ".xl":
            continue
        if not path.is_relative_to(root):
            raise ValueError(f"unexpected external xlang source {path}")
        parts = path.relative_to(root).parts
        if len(parts) >= 3 and parts[1] == "examples":
            found.add(path)
    if found != expected:
        raise ValueError(f"unexpected example sources for {lesson}: {sorted(found ^ expected)}")
    for path in expected:
        if recorded[path] != digest(path):
            raise ValueError(f"example source changed after compilation: {path}")


def verified_build(work, package, lesson, static):
    """Bind a successful compilation to its installed inputs and actual executable."""
    inputs = member(work, "inputs.json")
    image = member(work, "example.exe" if os.name == "nt" else "example")
    proof = json.loads(inputs.read_bytes())
    recorded = {Path(f["path"]).resolve(): f.get("sha256", "").lower() for f in proof["files"]}
    manifest = package / "xlang.package.json"
    if (not proof["complete"] or proof.get("XLANG_PACKAGE_PATH") or len(recorded) != len(proof["files"])
            or recorded.get(manifest.resolve()) != digest(manifest)):
        raise ValueError("expected the installed package and example")
    verify_example_inputs(package.parent.resolve(), lesson, recorded)
    result = dict(inputSha256=digest(inputs), imageSha256=digest(image))
    artifact = proof["artifact"]
    if (Path(artifact["path"]).resolve() != image.resolve()
            or artifact["sha256"].lower() != result["imageSha256"]):
        raise ValueError("input report does not describe the standalone program")
    if static:
        archive = member(package, static["file"])
        if recorded.get(archive.resolve()) != static["sha256"] or digest(archive) != static["sha256"]:
            raise ValueError(f"{package.name} did not link the installed static archive")
        result["archiveSha256"] = static["sha256"]
    return result


def reuse_case(roots, identity, key, package, lesson, static, stem, expected):
    """Read prior successes only from explicitly selected local runs. Never run an old image."""
    for root in roots:
        try:
            work = member(root, key, directory=True)
            checkpoint = json.loads(member(work, "passed.json").read_bytes())
            if checkpoint["identity"] != identity or checkpoint["key"] != key:
                continue
            # Rebuild the expected row. Do not trust prior success flags or follow saved paths.
            row = dict(example=stem, jit=expected, aot=expected)
            if key == "xacme/read_account":
                row["fixture"] = "synthetic XACME store"
            row.update(verified_build(work, package, lesson, static))
            if checkpoint["case"] == row:
                return dict(row, reusedFrom=str(work))
        except (OSError, ValueError, TypeError, KeyError, AttributeError):
            # Interrupted, malformed or stale entries get a fresh JIT and AOT run.
            continue
    return None


def run_samples(stage, out, jobs, *, timeout=240, packages=None, practice=False, reviewed=False,
                resume_from=(), report_only=True):
    if practice and reviewed:
        raise ValueError("choose either practice or reviewed programs")
    if jobs < 1 or timeout < 1:
        raise ValueError("jobs and timeout must be positive")
    selection = list(CASES if packages is None else packages)
    if not selection or len(set(selection)) != len(selection) or not set(selection) <= CASES.keys():
        raise ValueError("select one or more distinct XRT package names")
    stage_file = stage / "report.json"
    stage_digest = digest(stage_file)
    checks = json.loads(stage_file.read_bytes())
    roots = [Path(p).resolve() for p in resume_from]
    if roots and "extlibsSha256" not in checks:
        raise ValueError("resuming requires an assembled kit with a complete package digest")
    for root in roots:
        if not root.is_dir() or out.resolve().is_relative_to(root):
            raise ValueError("use existing prior runs and a fresh output outside them")
    if checks["passed"] != checks["total"] or CASES.keys() != checks["packages"].keys():
        raise ValueError("stage all XRT packages with check_xrt_examples.py first")
    if reviewed:
        from xrt_example_outputs import reviewed_programs
        cases_to_run = reviewed_programs(checks, selection)
    else:
        cases_to_run = []
        for name in selection:
            stem, expected = CASES[name]
            cases_to_run.append((name, stem, expected))
            if practice:
                for extra, _, expected in exercises(name, stem):
                    cases_to_run.append((name, extra, expected))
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
    identity = dict(stagingSha256=stage_digest, stage=str(stage.resolve()), platform=os.name,
                    runnerSha256=digest(Path(__file__)), timeoutSeconds=timeout)
    env = dict(os.environ)
    env.pop("XLANG_SDK_ROOT", None)
    env.pop("XLANG_PACKAGE_PATH", None)
    out.mkdir(parents=True, exist_ok=False)

    def invoke(command, directory, run_env):
        # Compiler and example subprocesses can create files outside cwd.
        # Even a retained checkpoint only needs the explicitly named outputs.
        with TemporaryDirectory(dir=directory.resolve(), prefix="tmp-") as scratch:
            local = dict(run_env, TMPDIR=scratch, TMP=scratch, TEMP=scratch)
            result = subprocess.run(command, cwd=directory, env=local, timeout=timeout, capture_output=True)
        if result.returncode:
            raise ValueError(f"exit {result.returncode}: " + (result.stdout + result.stderr).decode("utf8", "replace")[-1200:])
        return result.stdout.decode("utf8").replace("\r\n", "\n").strip()

    def test(item):
        if report_only:
            # Only the case we just created is disposable. Staging and
            # any verified inputs from a previous run remain read-only.
            with TemporaryDirectory(dir=out, prefix="sample-") as scratch:
                return execute(item, Path(scratch))
        return execute(item, out)

    def execute(item, destination):
        name, stem, expected = item
        key = f"{name}/{stem}" if practice or reviewed else name
        package = runtime / "extlibs" / name
        lesson = package / "examples" / f"{stem}.xl"
        work = destination / key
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
            static = checks["packages"][name].get("static")
            cached = reuse_case(roots, identity, key, package, lesson, static, stem, expected)
            if cached is not None:
                print(key, "verified prior JIT + AOT", flush=True)
                return key, cached
            work.mkdir(parents=True)
            run_env = env
            if key == "xacme/read_account":
                run_env = account_fixture(work, xl, invoke, env)
                row["fixture"] = "synthetic XACME store"
            row["jit"] = invoke([xl, "run", lesson], work, run_env)
            if row["jit"] != expected:
                raise ValueError(f"unexpected JIT result: {row['jit']}")
            invoke([xl, "build", lesson, "--input-report", inputs, "-o", image], work, run_env)
            row.update(verified_build(work, package, lesson, static))
            row["aot"] = invoke([image], work, run_env)
            if row["aot"] != expected:
                raise ValueError(f"unexpected standalone result: {row['aot']}")
            if not report_only and "extlibsSha256" in checks:
                checkpoint = dict(identity=identity, key=key, case=row)
                partial = work / "passed.tmp"
                partial.write_text(json.dumps(checkpoint, ensure_ascii=False) + "\n", encoding="utf8")
                partial.replace(work / "passed.json")
        except (ValueError, OSError, KeyError, TypeError, AttributeError, subprocess.TimeoutExpired) as error:
            row["error"] = str(error)
        print(key, row.get("error", "JIT + AOT passed"), flush=True)
        return key, row

    with ThreadPoolExecutor(jobs) as pool:
        cases = dict(pool.map(test, cases_to_run))
    passed = sum("error" not in row for row in cases.values())
    if digest(stage_file) != stage_digest:
        raise ValueError("stage report changed during sample run")
    result = dict(stagingSha256=stage_digest, revision=checks["revision"],
                  cases=cases, passed=passed, total=len(cases),
                  timeoutSeconds=timeout, allPackages=set(selection) == CASES.keys())
    if report_only:
        result["reportOnly"] = True
    if roots:
        result.update(reused=sum("reusedFrom" in row for row in cases.values()),
                      resumeFrom=[str(root) for root in roots])
    if practice:
        result.update(practice=True, packageCount=len(selection))
    if reviewed:
        result.update(reviewed=True, packageCount=len(selection))
    (out / "report.json").write_text(json.dumps(result, ensure_ascii=False, indent=2) + "\n", encoding="utf8")
    unit = "programs" if practice or reviewed else "packages"
    print(f"{passed}/{len(cases)} {unit} passed JIT and standalone AOT")
    return passed == len(cases)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--stage", type=Path, required=True, help="output of check_xrt_examples.py")
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--jobs", type=int, default=3)
    storage = parser.add_mutually_exclusive_group()
    storage.add_argument("--report-only", action="store_true", default=True,
                         help="discard each build immediately and keep only report.json (default)")
    storage.add_argument("--keep-checkpoints", dest="report_only", action="store_false",
                         help="keep builds temporarily for a follow-up verification with --resume-from")
    parser.add_argument("--resume-from", type=Path, action="append", default=[],
                        help="reuse verified kit results from this prior output directory, repeat for more runs")
    group = parser.add_mutually_exclusive_group()
    group.add_argument("--reviewed", action="store_true",
                       help="run every reviewed installed program, failing on missing or unknown programs")
    group.add_argument("--practice", action="store_true",
                       help="also run the two guided exercises in each selected package")
    parser.add_argument("--package", action="append", choices=sorted(CASES), dest="packages",
                        help="rerun only this package from the full stage, repeat for more packages")
    parser.add_argument("--timeout", type=int, default=240, help="seconds per command (default 240)")
    args = parser.parse_args(argv)
    if args.jobs < 1 or args.timeout < 1:
        parser.error("--jobs and --timeout must be positive")
    if args.packages and len(set(args.packages)) != len(args.packages):
        parser.error("duplicate --package")
    ok = run_samples(args.stage.resolve(), args.out.resolve(), args.jobs,
                     timeout=args.timeout, packages=args.packages, practice=args.practice, reviewed=args.reviewed,
                     resume_from=args.resume_from, report_only=args.report_only)
    return 0 if ok else 1


if __name__ == "__main__":
    raise SystemExit(main())
