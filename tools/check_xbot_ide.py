"""Drive the IDE's native project test command against a temporary cart project."""
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess

from check_xbot_web import test_site
from check_xcdp import BINDINGS, XL, browser_path, workspace


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--browser", type=Path)
    parser.add_argument("--ide", type=Path, default=XL.with_name("xlang_ide.exe"))
    parser.add_argument("--sdk", action="store_true", help="use the cart example and packages shipped with the IDE")
    args = parser.parse_args()
    ide = args.ide.resolve(strict=True)
    example = (ide.parent / "extlibs" if args.sdk else BINDINGS) / "xbot.web/examples/cart"
    project = json.loads((example / "main.xlp").read_text(encoding="utf-8"))
    config = json.loads((example / "webtest.json").read_text(encoding="utf-8"))
    test = project["ide"]["configurations"][0]["test"]
    # Relocate only repository-relative paths for the scratch copy. The real
    # IDE resolves the project and launches the unmodified test arguments.
    program = (example / test["program"]).resolve(strict=True)
    if args.sdk:
        assert program == (ide.parent / "xl.exe").resolve()
        assert "XLANG_PACKAGE_PATH" not in test.get("environment", {})
    else:
        packages = (example / test["environment"]["XLANG_PACKAGE_PATH"]).resolve(strict=True)
        assert program == XL.resolve() and packages == BINDINGS.resolve()
        test["environment"]["XLANG_PACKAGE_PATH"] = str(packages)
    test["program"] = str(program)
    with workspace() as work:
        shutil.copyfile(example / "main.xl", work / "main.xl")
        manifest = work / "main.xlp"
        manifest.write_text(json.dumps(project, ensure_ascii=False), encoding="utf-8")
        env = dict(os.environ, TEMP=str(work), TMP=str(work), TMPDIR=str(work),
                   XCDP_BROWSER=str((args.browser or browser_path()).resolve()))
        env.pop("XLANG_PACKAGE_PATH", None)
        with test_site(1) as origin:
            config["baseURL"] = origin
            (work / "webtest.json").write_text(json.dumps(config), encoding="utf-8")
            # --wait-task has a 30-second ceiling. Bound rendering instead, so
            # a cold JIT and the owned browser can both finish on busy CI hosts.
            command = [ide, "--project", manifest, "--configuration", "cart", "--compiler", program,
                       "--task", "test", "--hidden", "--frames", "5400", "--no-session",
                       "--session-root", work / "session", "--settings", work / "settings.json",
                       "--diagnostic-root", work / "diagnostics", "--no-auto-diagnostics"]
            result = subprocess.run(command, cwd=ide.parent, env=env, timeout=300, capture_output=True,
                                    creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
            reports = list(work.glob("test-results/run-*/report.json"))
            if result.returncode or len(reports) != 1:
                print((result.stdout + result.stderr).decode("utf-8",errors="replace")[-1000:])
                for log in work.rglob("*"):
                    if log.is_file() and (log.name.lower().endswith("test.log") or "diagnostics" in log.parts):
                        print(log.name)
                        print(log.read_text(encoding="utf-8", errors="replace")[-1200:])
                raise AssertionError(f"IDE exit {result.returncode}, reports {reports}")
            report = json.loads(reports[0].read_text(encoding="utf-8"))
            case, = report["results"]
            assert report["exitCode"] == 0 and case["name"] == "cart.add-one" and case["status"] == "passed", report
            assert reports[0].with_name("index.html").is_file()
            assert not list(work.glob("xbot-web-*"))
    print("xbot.web IDE project test ok")


if __name__ == "__main__":
    main()
