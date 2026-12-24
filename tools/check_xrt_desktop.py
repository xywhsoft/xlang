"""Run one reviewed XRT lesson per package in the Windows GUI with its adjacent toolchain."""

import argparse
import json
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess

from check_xrt_editor import CASES, require
from check_xrt_package_inputs import BINDINGS, ROOT, digest, member
from eco_packages import XRT_BINDINGS, digest as tree_hash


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


def copy_lesson(runtime, package, directory):
    filename = CASES[package][0]
    files = [filename]
    if package == "xws-client":
        files.append("loopback_peer.xl")
    directory.mkdir(parents=True)
    for name in files:
        key = f"{package}/examples/{name}"
        source = member(runtime / "extlibs", key)
        require(source.read_text("utf8") == member(BINDINGS, key).read_text("utf8"),
                f"unexpected lesson contents: {key}")
        shutil.copyfile(source, directory / name)
        require(digest(directory / name) == digest(source), f"copy changed: {key}")
    return directory / filename


def run_case(runtime, package, work, env):
    entry = copy_lesson(runtime, package, work / "独立示例 25")
    image = work / "view.png"
    args = [runtime / "xlang_ide.exe", "--hidden", "--no-session", "--settings", work / "settings.json",
            "--session-root", work / "session", "--diagnostic-root", work / "errors", "--frames", "60",
            "--size", "1280", "820", "--open-file", entry, "--task", "run-file", "--wait-task",
            "--screenshot", image]
    result = subprocess.run(args, cwd=work, env=env, timeout=150, capture_output=True,
                            creationflags=subprocess.CREATE_NO_WINDOW)
    (work / "stdout.log").write_bytes(result.stdout)
    (work / "stderr.log").write_bytes(result.stderr)
    require(result.returncode == 0, f"{package}: GUI exited with {result.returncode}, see {work}")
    frames = task_result(result.stdout.decode("utf8"), entry.name)
    with image.open("rb") as stream:
        header = stream.read(24)
    require(header.startswith(b"\x89PNG\r\n\x1a\n") and header[16:24] == struct.pack(">II", 1280, 820),
            f"{package}: expected a 1280 by 820 screenshot")
    return dict(example=entry.name, frames=frames, sourceSha256=digest(entry), screenSha256=digest(image),
                taskSha256=digest(work / "stdout.log"), stderrSha256=digest(work / "stderr.log"))


def verify(runtime, out):
    require(os.name == "nt", "this check uses the Windows GUI")
    require(set(CASES) == set(XRT_BINDINGS), "incomplete lesson list")
    require(not any(out.is_relative_to(p) for p in (runtime, ROOT / "release")),
            "keep test output outside the runtime")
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
    for package in CASES:
        cases[package] = run_case(runtime, package, out / package, env)
        print(package, cases[package]["example"], "passed", flush=True)
    require(inputs() == original, "IDE, catalog, toolchain or packages changed during checks")
    report = dict(inputsSha256=original, cases=cases, scope="One successful GUI run-file task per package. "
                  "Checks the task and target. Program output is covered separately by check_xrt_sample_runs.")
    (out / "report.json").write_text(json.dumps(report, indent=2, ensure_ascii=False) + "\n", encoding="utf8")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--runtime", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    verify(args.runtime.resolve(), args.out.resolve())
