"""Bounded, noninteractive IDE checks. Diagnostic files stay outside release/."""
import argparse
import json
from pathlib import Path
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def exercise(sdk, folder, project):
    case = folder / ("workspace" if project else "single")
    case.mkdir(parents=True)
    source = case / "frames.xl"
    shutil.copyfile(ROOT / "test/profile/frames.xl", source)
    report = case / "reports"
    args = [sdk/"xlang_ide.exe", "--hidden", "--no-session", "--frames", "8",
            "--session-root", case/"session", "--diagnostic-root", case/"diagnostics",
            "--size", "1440", "940", "--open-file", source, "--compiler", sdk/"xl.exe",
            "--profile-smoke", report, "--screenshot", case/"report.png"]
    if project:
        (case/"game.xlp").write_text(json.dumps(dict(format="xlang-project-1", kind="exe",
            entry="frames.xl", ide=dict(configurations=[dict(id="preview", output="bin/demo.exe")]))))
        workspace = case / "demo.xlw"
        workspace.write_text(json.dumps(dict(format="xlang-workspace-1", name="Profile",
            startupProject="game", ide=dict(releaseDirectory="dist"),
            projects=[dict(id="game", path="game.xlp")])))
        args.extend(["--workspace", workspace, "--configuration", "preview"])
    si = subprocess.STARTUPINFO()
    si.dwFlags |= subprocess.STARTF_USESHOWWINDOW
    si.wShowWindow = subprocess.SW_HIDE
    proc = subprocess.run(args, cwd=sdk, capture_output=True, timeout=55, startupinfo=si)
    log = proc.stdout + proc.stderr
    (case / "result.log").write_bytes(log)
    assert proc.returncode == 0, (case, proc.returncode, log.decode("utf8", "replace")[-1200:])
    assert (case / "report.png").stat().st_size > 5000
    raw, = report.glob("*.xlprof")
    html, = report.glob("*.html")
    assert '"diff":1' in html.read_text(encoding="utf8")
    data = json.loads(subprocess.check_output([sdk/"xl.exe", "profile", "report", raw, "--format", "json"]))
    assert data["frames"] == 6 and data["complete"] and not data["dropped"]
    assert not project or data["configuration"] == "preview"
    assert not list(report.glob("*.control")) and not list(report.glob("*.json"))
    assert not list(case.rglob(".xlprof-*.exe"))
    print("IDE profile OK", case, flush=True)


def check(sdk, folder):
    for project in (False, True):
        exercise(sdk, folder, project)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sdk", type=Path, default=ROOT / "release/win_x64")
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    if args.output:
        check(args.sdk.resolve(), args.output.resolve())
    else:
        with tempfile.TemporaryDirectory(prefix="xide-profile-") as folder:
            check(args.sdk.resolve(), Path(folder))
