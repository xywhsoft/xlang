"""Exercise xbot.web's public Suite API, CLI, exit codes and report contents."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import xml.etree.ElementTree as ET

from check_xbot_web import test_site
from check_xcdp import BINDINGS, ROOT, XL, browser_path, workspace


def verify(command, work, env, smoke):
    config = work / "project.json"
    output = work / "reports"

    def run(options, expected):
        print("+", *command, *options, flush=True)
        child = subprocess.run([*command, *options], cwd=ROOT, env=env, timeout=150)
        if child.returncode != expected:
            raise AssertionError(f"exit {child.returncode}, expected {expected}")
        pending = list(work.glob("xbot-web-*"))
        if pending:
            raise AssertionError(f"profile leak: {pending}")

    run(["--grep", "missing"], 3)
    config.write_text('{"unknown":true}', encoding="utf-8")
    run(["--config", config], 2)
    run(["--grep"], 2)
    run(["--shard", "0/2"], 2)
    run(["--shard", "3/2"], 2)

    def suite(grep, expected, writes=0, shard=None, **settings):
        before = set(output.glob("run-*"))
        with test_site(writes) as origin:
            config.write_text(json.dumps(dict(browser="chromium", baseURL=origin + "/",
                                              outputDir="reports", **settings)), encoding="utf-8")
            options = ["--config", config, "--grep", grep]
            if shard:
                options += ["--shard", shard]
            run(options, expected)
        folder, = set(output.glob("run-*")) - before
        report = json.loads((folder / "report.json").read_text(encoding="utf-8"))
        assert report["runId"] == folder.name and report["exitCode"] == expected, report
        junit = ET.parse(folder / "junit.xml").getroot()
        assert int(junit.get("tests")) == len(report["results"]) + int(bool(report["error"]))
        html = (folder / "index.html").read_text(encoding="utf-8")
        assert "<script>" not in html and "url-not-for-report" not in html
        assert int(junit.get("failures")) == sum(c["status"] == "failed" for c in report["results"])
        assert int(junit.get("errors")) == sum(c["status"] == "error" for c in report["results"]) + int(bool(report["error"]))
        for case in report["results"]:
            attempt = folder / case["attemptId"]
            result = json.loads((attempt / "result.json").read_text(encoding="utf-8"))
            assert result == case
            assert case["attemptId"] + "/steps.jsonl" in html
            if case["name"] == "normal.read":
                assert "检查 &lt;script&gt; &amp; 状态" in html
            trace = (attempt / "steps.jsonl").read_text(encoding="utf-8")
            assert "url-not-for-report" not in trace + json.dumps(result)
            events = [json.loads(line) for line in trace.splitlines()]
            assert events[0]["operation"] == "caseStart" and events[-1]["operation"] == "caseEnd"
            assert [e["seq"] for e in events] == list(range(1, len(events) + 1))
            assert all(e["runId"] == folder.name and e["attemptId"] == case["attemptId"] for e in events)
            if case["screenshot"]:
                assert (attempt / "failure.png").read_bytes().startswith(b"\x89PNG\r\n\x1a\n")
            else:
                assert not (attempt / "failure.png").exists()
        return report["results"]

    normal = suite("normal", 0, 1)
    assert [x["name"] for x in normal] == ["normal.write", "normal.read"]
    assert all(x["status"] == "passed" and not x["screenshot"] for x in normal)
    if smoke:
        return
    left = suite("normal", 0, 1, shard="1/2")
    right = suite("normal", 0, 0, shard="2/2")
    assert [x["attemptId"] for x in left + right] == [x["attemptId"] for x in normal]
    failure, = suite("negative.assertion", 1)
    assert failure["screenshot"] == "failure.png" and "ActionTimeout" in failure["error"], failure
    broken, = suite("negative.cleanup", 2, artifacts="off")
    assert "cleanup failed" in broken["cleanupError"] and "ActionTimeout" in broken["error"], broken
    assert not broken["screenshot"] and broken["screenshotError"] == "disabled"
    expired, = suite("negative.timeout", 1, testTimeoutMs=2500)
    assert "TestTimeout" in expired["error"] and expired["durationMs"] < 15000, expired
    assert expired["screenshot"] == "failure.png", expired
    stopped, = suite("negative.browser", 2)
    assert stopped["error"] and "browser disconnected" in stopped["cleanupError"], stopped
    assert not stopped["screenshot"] and stopped["screenshotError"], stopped
    assert not suite("normal", 2, executablePath="not-a-browser")


def example(command, work, env):
    project = BINDINGS / "xbot.web/examples/cart"
    config = json.loads((project / "webtest.json").read_text(encoding="utf-8"))
    with test_site(1) as origin:
        config["baseURL"] = origin
        settings = work / "example.json"
        settings.write_text(json.dumps(config), encoding="utf-8")
        subprocess.run([*command, "--config", settings, "--grep", "cart"], cwd=ROOT, env=env,
                       timeout=150, check=True)
    if list(work.glob("xbot-web-*")):
        raise AssertionError("cart profile leak")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--browser", type=Path)
    parser.add_argument("--xl", type=Path, default=XL)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--jit-only", action="store_true")
    mode.add_argument("--aot-only", action="store_true")
    parser.add_argument("--smoke", action="store_true")
    parser.add_argument("--example", action="store_true")
    args = parser.parse_args()
    source = BINDINGS / "xbot.web/test/runner.xl"
    if args.example:
        source = BINDINGS / "xbot.web/examples/cart/main.xlp"

    def check(command):
        if args.example:
            example(command, work, env)
        else:
            verify(command, work, env, args.smoke)

    with workspace() as work:
        env = dict(os.environ, XLANG_PACKAGE_PATH=str(BINDINGS), TEMP=str(work), TMP=str(work),
                   TMPDIR=str(work), XCDP_BROWSER=str((args.browser or browser_path()).resolve()))
        subprocess.run([args.xl, "check", source], cwd=ROOT, env=env, check=True, timeout=120)
        if not args.aot_only:
            check([args.xl, "run", source, "--"])
        if not args.jit_only:
            exe = work / ("suite.exe" if os.name == "nt" else "suite")
            subprocess.run([args.xl, "build", source, "-o", exe], cwd=ROOT, env=env, check=True, timeout=240)
            check([exe])
    print("xbot.web runner ok")


if __name__ == "__main__":
    main()
