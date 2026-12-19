"""Exercise worker barriers, flaky classification and a child process that exits early."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import xml.etree.ElementTree as ET

from check_xbot_web import test_site
from check_xcdp import BINDINGS, ROOT, XL, browser_path, workspace


def run_suite(command, env, parent, grep, retries, expected):
    output = parent / grep.rstrip(".")
    output.mkdir(parents=True)
    project = output / "project.json"
    with test_site(0) as origin:
        settings = dict(baseURL=origin, outputDir="out", testTimeoutMs=90000, artifacts="off")
        project.write_text(json.dumps(settings), encoding="utf-8")
        child = subprocess.run([*command, "--config", project, "--grep", grep,
                                "--workers", "2", "--retries", str(retries)],
                               cwd=ROOT, env=env, timeout=900)
    assert child.returncode == expected, child.returncode
    folder, = (output / "out").glob("run-*")
    summary = json.loads((folder / "report.json").read_text(encoding="utf-8"))
    assert summary["exitCode"] == expected
    assert not list(Path(env["TEMP"]).glob("xw-*")), "worker scratch directory leak"
    xml = ET.parse(folder / "junit.xml").getroot()
    html = (folder / "index.html").read_text(encoding="utf-8")
    if expected == 0:
        first, second = summary["results"]
        assert first["status"] == "passed" and second["status"] == "flaky", summary
        assert [row["status"] for row in second["attempts"]] == ["failed", "passed"]
        assert "first attempt failed" in second["attempts"][0]["error"]
        assert xml.get("tests") == "2" and xml.get("failures") == xml.get("errors") == "0"
        assert "case-2/1/" in html and "case-2/2/" in html
        for case in summary["results"]:
            for attempt in case["attempts"]:
                assert (folder / attempt["attemptId"] / "result.json").is_file()
    else:
        failed, = summary["results"]
        assert "17" in failed["cleanupError"] and xml.get("errors") == "1", failed


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--browser", type=Path)
    parser.add_argument("--xl", type=Path, default=XL)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--aot-only", action="store_true")
    mode.add_argument("--jit-only", action="store_true")
    args = parser.parse_args()
    with workspace() as work:
        env = dict(os.environ, XLANG_PACKAGE_PATH=str(BINDINGS), TEMP=str(work), TMP=str(work),
                   TMPDIR=str(work), XCDP_BROWSER=str((args.browser or browser_path()).resolve()))
        source = BINDINGS / "xbot.web/test/workers.xl"
        subprocess.run([args.xl, "check", source], cwd=ROOT, env=env, timeout=180, check=True)
        commands = []
        if not args.aot_only:
            commands.append([args.xl, "run", source, "--"])
        if not args.jit_only:
            exe = work / ("workers.exe" if os.name == "nt" else "workers")
            subprocess.run([args.xl, "build", source, "-o", exe], cwd=ROOT, env=env, timeout=240, check=True)
            commands.append([exe])
        for i, command in enumerate(commands):
            run_suite(command, env, work / str(i), "group.", 1, 0)
            run_suite(command, env, work / str(i), "lost.worker", 0, 2)
    print("xbot.web isolated workers ok")


if __name__ == "__main__":
    main()
