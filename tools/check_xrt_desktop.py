"""Run one reviewed XRT lesson per package in the Windows GUI with its adjacent toolchain."""

import argparse
import json
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
from tempfile import TemporaryDirectory

from check_xrt_editor import CASES, require
from check_xrt_examples import kit_lesson_sources
from check_xrt_package_inputs import BINDINGS, ROOT, digest, member
from eco_packages import XRT_BINDINGS, digest as tree_hash
from xrt_example_outputs import catalog
from xrt_example_guide import local_imports, walk_sources


def task_result(log, filename):
    tasks = [line for line in log.splitlines() if line.startswith("Task #")]
    targets = [line for line in log.splitlines() if line.startswith("Task target:")]
    require(len(tasks) == 1 and re.fullmatch(
        r"Task #\d+: state=3 built=1 ran=1 code=0 tested=0 kind=1", tasks[0].rstrip()),
        f"{filename}: IDE did not report a successful build and run")
    require(targets == ["Task target: " + filename], f"{filename}: wrong IDE target")
    frames = re.findall(r"^xlang IDE: rendered (\d+) frames; .*C and xlang registered", log, re.MULTILINE)
    require(len(frames) == 1 and int(frames[0]) >= 60, f"{filename}: incomplete GUI run")
    return int(frames[0])


def copy_lesson(runtime, package, directory, *, filename=None):
    """Copy the verified entry and its imports with their installed relative paths."""
    installed = (runtime / "extlibs").resolve()
    entry = f"{package}/examples/{filename or CASES[package][0]}"
    originals = {}

    def imports(key):
        source = member(installed, key)
        name, relative = key.split("/", 1)
        if name not in originals:
            # Hosted MQTT examples and the shared TLS fixture have separate source roots.
            originals[name] = kit_lesson_sources(name, native=True, bindings=BINDINGS, root=ROOT)
        original = originals[name].get(Path(relative))
        require(original is not None and original.resolve().is_relative_to(ROOT.resolve()),
                f"missing or external lesson source: {key}")
        require(source.read_text("utf8") == original.read_text("utf8"),
                f"unexpected lesson contents: {key}")
        for helper in local_imports(source, installed):
            yield helper.relative_to(installed).as_posix()

    sources = walk_sources(entry, imports)
    directory.mkdir(parents=True)
    for key in sources:
        source = member(installed, key)
        target = directory / key
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(source, target)
        require(digest(target) == digest(source), f"copy changed: {key}")
    return directory / entry


def select_lessons(lesson):
    if lesson is None:
        return {package: case[0] for package, case in CASES.items()}
    package, _, filename = lesson.partition("/")
    require(package in CASES and filename.endswith(".xl")
            and filename[:-3] in catalog(hosted_mqtt=True)[package], f"unknown runnable lesson: {lesson}")
    return {package: filename}


def run_case(runtime, package, work, env, *, timeout=150, filename=None, fixed_frames=None):
    require(fixed_frames is None or type(fixed_frames) is int and 60 <= fixed_frames <= 2147483647,
            "expected a frame count between 60 and 2147483647")
    work.mkdir(parents=True)
    evidence = work.resolve()
    with TemporaryDirectory(dir=evidence, prefix="task-") as scratch:
        folder = Path(scratch)
        temp = folder / "tmp"
        temp.mkdir()
        active = dict(env, TEMP=str(temp), TMPDIR=str(temp), TMP=str(temp))
        return run_task(runtime, package, folder, active, evidence, timeout, filename, fixed_frames)


def run_task(runtime, package, work, env, evidence, timeout, filename, fixed_frames):
    entry = copy_lesson(runtime, package, work / "独立示例 25", filename=filename)
    image = evidence / "view.png"
    # --wait-task has its own 30 s deadline. A fixed run still requires a completed task and a process timeout.
    wait = ["--wait-task"] if fixed_frames is None else []
    args = [runtime / "xlang_ide.exe", "--hidden", "--no-session", "--settings", work / "settings.json",
            "--session-root", work / "session", "--diagnostic-root", work / "errors", "--frames", str(fixed_frames or 60),
            "--size", "1280", "820", "--open-file", entry, "--task", "run-file", *wait,
            "--screenshot", image]
    result = subprocess.run(args, cwd=work, env=env, timeout=timeout, capture_output=True,
                            creationflags=subprocess.CREATE_NO_WINDOW)
    (evidence / "stdout.log").write_bytes(result.stdout)
    (evidence / "stderr.log").write_bytes(result.stderr)
    require(result.returncode == 0, f"{package}: GUI exited with {result.returncode}, see {evidence}")
    frames = task_result(result.stdout.decode("utf8"), entry.name)
    require(fixed_frames is None or frames == fixed_frames, f"{package}: unexpected fixed frame count")
    with image.open("rb") as stream:
        header = stream.read(24)
    require(header.startswith(b"\x89PNG\r\n\x1a\n") and header[16:24] == struct.pack(">II", 1280, 820),
            f"{package}: expected a 1280 by 820 screenshot")
    return dict(example=entry.name, frames=frames, sourceSha256=digest(entry), screenSha256=digest(image),
                taskSha256=digest(evidence / "stdout.log"), stderrSha256=digest(evidence / "stderr.log"))


def verify(runtime, out, *, timeout=150, lesson=None, fixed_frames=None):
    require(os.name == "nt", "this check uses the Windows GUI")
    require(set(CASES) == set(XRT_BINDINGS), "incomplete lesson list")
    require(not any(out.is_relative_to(p) for p in (runtime, ROOT / "release")),
            "keep test output outside the runtime")
    selected = select_lessons(lesson)
    out.mkdir(parents=True)
    env = os.environ.copy()
    for name in ("XLANG_PACKAGE_PATH", "XLANG_SDK_ROOT"):
        env.pop(name, None)

    def inputs():
        return {key: tree_hash(runtime / key) for key in (
            "xl.exe", "xl.dll", "xlc.dll", "xge.dll", "xlangs.exe", "xlang_ide.exe",
            "include", "extlibs", "data/commands.json", "data/catalog-sources")}

    original = inputs()
    cases = {}
    for package, filename in selected.items():
        cases[package] = run_case(runtime, package, out / package, env, timeout=timeout,
                                  filename=filename, fixed_frames=fixed_frames)
        print(package, cases[package]["example"], "passed", flush=True)
    require(inputs() == original, "IDE, catalog, toolchain or packages changed during checks")
    report = dict(inputsSha256=original, cases=cases, fixedFrames=fixed_frames, waitTask=fixed_frames is None,
                  scope="One successful GUI run-file task per selected package. Checks the task and target. "
                        "Program output is covered separately by check_xrt_sample_runs.")
    (out / "report.json").write_text(json.dumps(report, indent=2, ensure_ascii=False) + "\n", encoding="utf8")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--runtime", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--timeout", type=int, default=150, help="seconds allowed per hidden IDE task")
    parser.add_argument("--lesson", help="check one reviewed entry, e.g. xtp/interop/ws_write.xl")
    parser.add_argument("--fixed-frames", type=int, help="render a fixed frame count instead of using --wait-task")
    args = parser.parse_args()
    if args.timeout < 1:
        parser.error("expected a positive timeout")
    verify(args.runtime.resolve(), args.out.resolve(), timeout=args.timeout, lesson=args.lesson,
           fixed_frames=args.fixed_frames)
