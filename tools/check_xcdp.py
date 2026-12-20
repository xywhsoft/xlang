"""Exercise package sources in a disposable headless Chromium instance."""
import argparse
from contextlib import contextmanager
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import time

ROOT = Path(__file__).resolve().parents[1]
BINDINGS = ROOT / "lib" / "bindings"
XL = ROOT / "release" / ("win_x64/xl.exe" if os.name == "nt" else "linux_x64/xl")


def browser_path():
    for path in (
        os.getenv("XCDP_BROWSER"),
        r"C:\Program Files\Google\Chrome\Application\chrome.exe",
        r"C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe",
        shutil.which("chromium"),
        shutil.which("google-chrome"),
    ):
        if path and Path(path).is_file():
            return Path(path)
    raise RuntimeError("Set XCDP_BROWSER to a local Chromium executable")


def active_port(child, profile):
    deadline = time.monotonic() + 15
    while time.monotonic() < deadline:
        if child.poll() is not None:
            raise RuntimeError(f"browser exited with {child.returncode}")
        try:
            lines = (profile / "DevToolsActivePort").read_text(encoding="ascii").splitlines()
            if len(lines) >= 2 and lines[0].isdigit() and lines[1].startswith("/devtools/browser/"):
                return lines[0]
        except OSError:
            pass
        time.sleep(.05)
    raise TimeoutError("browser startup timeout")


def run(args, env):
    print("+", *args, flush=True)
    subprocess.run(args, cwd=ROOT, env=env, check=True, timeout=90)


def start_browser(args):
    # Chromium may relaunch itself on Windows. Bind its descendants to a
    # private job, never select other browser processes by executable name.
    if os.name != "nt":
        return subprocess.Popen(args, start_new_session=True, stdout=subprocess.DEVNULL,
                                stderr=subprocess.DEVNULL), None
    import ctypes as c
    from ctypes import wintypes as w
    kernel = c.WinDLL("kernel32", use_last_error=True)
    kernel.CreateJobObjectW.argtypes = [w.LPVOID, w.LPCWSTR]
    kernel.CreateJobObjectW.restype = w.HANDLE
    kernel.AssignProcessToJobObject.argtypes = [w.HANDLE, w.HANDLE]
    kernel.TerminateJobObject.argtypes = [w.HANDLE, w.UINT]
    kernel.CloseHandle.argtypes = [w.HANDLE]
    job = kernel.CreateJobObjectW(None, None)
    if not job:
        raise c.WinError(c.get_last_error())
    try:
        child = subprocess.Popen(args, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                                 creationflags=subprocess.CREATE_NO_WINDOW)
        if not kernel.AssignProcessToJobObject(job, int(child._handle)):
            error = c.WinError(c.get_last_error())
            child.kill()
            child.wait()
            raise error
    except BaseException:
        kernel.CloseHandle(job)
        raise

    def stop_job():
        try:
            if not kernel.TerminateJobObject(job, 1):
                raise c.WinError(c.get_last_error())
        finally:
            kernel.CloseHandle(job)
    return child, stop_job


@contextmanager
def workspace():
    # On Windows child processes can hold the profile cache briefly after
    # the headless browser process has exited.
    work = tempfile.TemporaryDirectory(prefix="xcdp-test-")
    try:
        yield Path(work.name)
    finally:
        deadline = time.monotonic() + 60
        while True:
            try:
                work.cleanup()
                break
            except OSError:
                if time.monotonic() >= deadline:
                    raise
                time.sleep(.5)


@contextmanager
def test_browser(browser, profile, *, abrupt=False):
    child, stop_job = start_browser([
        browser, "--headless", "--no-first-run", "--no-default-browser-check",
        "--disable-extensions", "--disable-sync", "--disable-background-networking",
        "--disable-gpu-shader-disk-cache", "--disable-background-mode",
        "--remote-debugging-address=127.0.0.1", "--remote-debugging-port=0",
        f"--user-data-dir={profile}", "about:blank",
    ])
    try:
        yield child, active_port(child, profile)
        if abrupt:
            return
        try:
            child.wait(timeout=15)
        except subprocess.TimeoutExpired:
            print("browser still shutting down, closing the test process group", flush=True)
    finally:
        if stop_job:
            stop_job()
        if child.poll() is None:
            if not stop_job:
                child.terminate()
            try:
                child.wait(timeout=30)
            except subprocess.TimeoutExpired:
                child.kill()
                child.wait(timeout=30)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--browser", type=Path)
    parser.add_argument("--xl", type=Path, default=XL)
    parser.add_argument("--jit-only", action="store_true")
    parser.add_argument("--sdk", action="store_true", help="check the installed SDK without a source search path")
    parser.add_argument("--offline", action="store_true")
    parser.add_argument("--linux-guest", type=Path, help="cross-link both packages and run loopback in an offline Debian guest")
    options = parser.parse_args()
    env = dict(os.environ, XLANG_PACKAGE_PATH=str(BINDINGS))
    with workspace() as work:
        case = BINDINGS / "xcdp/test/loopback.xl"
        if options.sdk:
            if options.linux_guest:
                parser.error("--sdk tests the local SDK, not the cross-compiled guest")
            env.pop("XLANG_PACKAGE_PATH", None)
            case = Path(shutil.copyfile(case, work / case.name))
        if options.linux_guest:
            from xlpm_linux_guest import run as run_linux
            from check_cross import check_binary
            for name, source in [("protocol", case), ("web", BINDINGS / "xbot.web/test/browser.xl")]:
                output = work / name
                subprocess.run([options.xl, "build", source, "--cc", "clang", "--target", "linux_x64",
                                "--extlibs", BINDINGS, "-O0", "-o", output],
                               cwd=ROOT, env=env, timeout=1200, check=True)
                check_binary(output, "linux_x64")
                print("linux_x64 linked", name, flush=True)
            run_linux(options.linux_guest.resolve(), work / "protocol", work / "guest",
                      marker="xcdp loopback ok", loopback=True)
            return
        loopback = work / ("loopback.exe" if os.name == "nt" else "loopback")
        run([options.xl, "check", case], env)
        run([options.xl, "run", case], env)
        if not options.jit_only:
            run([options.xl, "build", case, "-o", loopback], env)
            run([loopback], env)
        if options.offline:
            return
        browser = options.browser or browser_path()
        script = BINDINGS / "xcdp/test/browser.xl"
        if options.sdk:
            script = Path(shutil.copyfile(script, work / script.name))
        run([options.xl, "check", script], env)
        profile = work / "profile"
        exe = work / ("probe.exe" if os.name == "nt" else "probe")
        if not options.jit_only:
            run([options.xl, "build", script, "-o", exe], env)
        with test_browser(browser, profile) as (child, port):
            env["XCDP_TEST_PORT"] = port
            env["XCDP_TEST_OWNED"] = "yes" if options.jit_only else "no"
            run([options.xl, "run", script], env)
            if not options.jit_only:
                env["XCDP_TEST_OWNED"] = "yes"
                run([exe], env)


if __name__ == "__main__":
    main()
