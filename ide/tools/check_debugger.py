"""Run bounded real IDE sessions with a matched GUI, LSP and compiler."""
import argparse
import json
import os
from pathlib import Path
import secrets
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def exercise(sdk, folder, mode):
    work = folder / mode
    work.mkdir()
    screen = work / "debug.png"
    program = ROOT / "test/debug/main.xl"
    target = []
    if mode == "project":
        # A workspace overrides the product directory and a session overrides
        # the active configuration. Only the selected one can link this image.
        src = work / "game"
        src.mkdir()
        out = work / "dist/win_x64"
        out.mkdir(parents=True)
        (out / "asset.txt").touch()
        (src / "helper.xl").write_bytes(program.with_name("helper.xl").read_bytes())
        main = program.read_text(encoding="utf8").replace('println("完成😀")', '''if file.exists(path.join(path.appDir(), "asset.txt")) and workArea() != 0
    println("完成")
end
extern "work_area" func workArea() as c_int''')
        program = src / "main.xl"
        program.write_text(main, encoding="utf8")
        (src / "main.c").write_text("#include <windows.h>\n"
            "int work_area(void) { RECT r; return SystemParametersInfoW(SPI_GETWORKAREA,0,&r,0); }\n")
        project = dict(format="xlang-project-1", kind="exe", entry="main.xl",
                       ide=dict(name="Sample", activeConfiguration="other", configurations=[
                           dict(id="other"), dict(id="native", output="other/sample.exe",
                                                  linkLibraries=["user32", "gdi32"])]))
        (src / "project.xlp").write_text(json.dumps(project))
        workspace = work / "demo.xlw"
        workspace.write_text(json.dumps(dict(format="xlang-workspace-1", name="Demo",
            startupProject="game", ide=dict(releaseDirectory="dist"),
            projects=[dict(id="game", path="game/project.xlp")])))
        target = ["--workspace", workspace, "--configuration", "native"]
    args = [sdk / "xlang_ide.exe", "--hidden", "--frames", "8", "--no-session",
            "--session-root", work / "session", "--diagnostic-root", work / "diagnostics",
            "--size", "1440", "940", *target, "--open-file", program, "--compiler", sdk / "xl.exe",
            "--debug-smoke", "--screenshot", screen]
    env = os.environ.copy()
    for key in ("XIDE_SMOKE_ATTACH", "XIDE_SMOKE_JIT", "XLD_ATTACH", "XLD_WAIT", "XLD_PIPE"):
        env.pop(key, None)
    startup = subprocess.STARTUPINFO()
    startup.dwFlags |= subprocess.STARTF_USESHOWWINDOW
    host = None
    if mode == "jit":
        env["XIDE_SMOKE_JIT"] = "1"
    if mode == "attach":
        token = secrets.token_hex(16)
        source = work / "动态脚本.xl"
        host = subprocess.Popen(
            [sys.executable, ROOT / "tools/debugger_embedded_host.py", sdk / "xlc.dll",
             source, "int n=42\nprintln(n)\n"], cwd=sdk, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
            env=dict(env, XLD_ATTACH=token, XLD_WAIT="1"))
        env["XIDE_SMOKE_ATTACH"] = f"{host.pid} {token}"
    try:
        p = subprocess.run(args, cwd=sdk, env=env, startupinfo=startup, capture_output=True, timeout=55)
        log = p.stdout + p.stderr
        if host:
            assert token.encode() not in log, "Attach token appeared in GUI diagnostics"
        (work / "result.log").write_bytes(log)
        assert p.returncode == 0 and screen.is_file() and screen.stat().st_size > 1024, (
            mode, p.returncode, log.decode(errors="replace")[-1024:])
        if mode == "project":
            assert list(out.iterdir()) == [out / "asset.txt"]
        if host:
            out, err = host.communicate(timeout=10)
            assert host.returncode == 0 and out.strip() == b"43", (out, err)
            assert not source.exists()
        print(f"IDE debugger {mode} OK", flush=True)
    finally:
        if host and host.poll() is None:
            host.kill()
            host.wait()


def check(sdk, folder):
    for mode in ("launch", "project", "jit", "attach"):
        exercise(sdk, folder, mode)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sdk", type=Path, default=ROOT / "release/win_x64")
    parser.add_argument("--output", type=Path, help="Save diagnostics to a new folder outside the SDK")
    args = parser.parse_args()
    if args.output:
        args.output.mkdir(parents=True)
        check(args.sdk.resolve(), args.output.resolve())
    else:
        with tempfile.TemporaryDirectory(prefix="xide-dap-") as folder:
            check(args.sdk.resolve(), Path(folder))
