"""Verify a failed visual comparison and fail-closed trace masks in a real browser."""
import argparse
import json
import os
from pathlib import Path
import subprocess

from check_xbot_web import test_site
from check_xcdp import BINDINGS, ROOT, XL, browser_path, workspace


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--browser", type=Path)
    parser.add_argument("--xl", type=Path, default=XL)
    parser.add_argument("--jit-only", action="store_true")
    args = parser.parse_args()
    source = BINDINGS / "xbot.web/test/trace.xl"
    with workspace() as work:
        env = dict(os.environ, XLANG_PACKAGE_PATH=str(BINDINGS), TEMP=str(work), TMP=str(work),
                   TMPDIR=str(work), XCDP_BROWSER=str((args.browser or browser_path()).resolve()))

        def verify(command, mode):
            config = work / "trace.json"
            with test_site(0) as origin:
                config.write_text(json.dumps(dict(baseURL=origin, trace=True, screenshotMask="output",
                                                  outputDir=mode, testTimeoutMs=60000)), encoding="utf-8")
                result = subprocess.run([*command, "--config", config], cwd=ROOT, env=env, timeout=240)
                assert result.returncode == 1
            folder, = (work / mode).glob("run-*")
            report = json.loads((folder / "report.json").read_text(encoding="utf-8"))
            visual, missing = report["results"]
            assert visual["source"] == "trace.xl:9" and visual["status"] == "failed", visual
            assert "VisualMismatch" in visual["error"], visual
            assert "ScreenshotMaskError" in missing["screenshotError"] and not missing["screenshot"], missing
            run = folder / visual["attemptId"]
            events = [json.loads(row) for row in (run / "steps.jsonl").read_text(encoding="utf-8").splitlines()]
            assert any(e["operation"] == "console" and e["detail"] == "warning" for e in events), events
            assert any(e["operation"] == "response" and "/cart" in e["detail"] for e in events)
            assert [e["detail"] for e in events if e["operation"] == "checkpoint"] == [
                "before", "first view", "failed"], events
            html = (folder / "index.html").read_text(encoding="utf-8")
            for name in ("failure.png", "actual.png", "diff.png", "trace-2.png"):
                assert (run / name).read_bytes().startswith(b"\x89PNG") and name in html, name
            for token in ("trace.xl:9", "first view", "DOM", "trace-2.json", "button"):
                assert token in html, token
            lost = folder / missing["attemptId"]
            assert not (lost / "failure.png").exists() and not (lost / "trace-2.png").exists()
            for item in folder.rglob("*"):
                if item.is_file() and item.suffix in (".json", ".jsonl", ".html", ".xml"):
                    text = item.read_text(encoding="utf-8")
                    assert "query-value" not in text and "console-value" not in text, item
            assert not list(work.glob("xbot-web-*"))

        subprocess.run([args.xl, "check", source], cwd=ROOT, env=env, check=True, timeout=240)
        verify([args.xl, "run", source, "--"], "jit")
        if not args.jit_only:
            exe = work / ("trace.exe" if os.name == "nt" else "trace")
            subprocess.run([args.xl, "build", source, "-o", exe], cwd=ROOT, env=env, check=True, timeout=300)
            verify([exe], "aot")
    print("xbot.web trace and masks ok")


if __name__ == "__main__":
    main()
