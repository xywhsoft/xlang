"""Check xbot.web source packages and real disposable Chromium profiles."""
import argparse
import os
from pathlib import Path
import subprocess

from check_xcdp import BINDINGS, ROOT, XL, browser_path, workspace


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--browser", type=Path)
    parser.add_argument("--xl", type=Path, default=XL)
    parser.add_argument("--jit-only", action="store_true")
    parser.add_argument("--ocr", action="store_true")
    parser.add_argument("--repeat", type=int, default=2, help="cart iterations, no retries")
    parser.add_argument("--case", choices=["browser", "device", "ocr", "locators"])
    options = parser.parse_args()
    if not 1 <= options.repeat <= 1000:
        parser.error("--repeat must be in 1..1000")
    browser = options.browser or browser_path()
    cases = ["browser", "device", "locators"]
    if options.ocr:
        cases.append("ocr")
    if options.case:
        cases = [options.case]

    with workspace() as work:
        env = dict(os.environ, XLANG_PACKAGE_PATH=str(BINDINGS),
                   XCDP_BROWSER=str(browser.resolve()), TEMP=str(work), TMP=str(work),
                   TMPDIR=str(work), XBOT_WEB_REPEAT=str(options.repeat))

        def run(*args):
            print("+", *args, flush=True)
            subprocess.run(args, cwd=ROOT, env=env, check=True, timeout=180 + 10 * options.repeat)
            pending = list(work.glob("xbot-web-*"))
            if pending:
                raise RuntimeError(f"browser profiles not released: {pending}")

        for case in cases:
            source = BINDINGS / f"xbot.web/test/{case}.xl"
            run(options.xl, "check", source)
            run(options.xl, "run", source)
            if not options.jit_only:
                exe = work / (case + (".exe" if os.name == "nt" else ""))
                run(options.xl, "build", source, "-o", exe)
                run(exe)


if __name__ == "__main__":
    main()
