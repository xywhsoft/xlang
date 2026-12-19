"""Compare local cart behavior across two clients using the same Chromium executable."""
import argparse
import json
import os
from pathlib import Path
import subprocess

from check_xbot_web import test_site
from check_xcdp import BINDINGS, ROOT, XL, browser_path, test_browser, workspace


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--browser", type=Path)
    parser.add_argument("--xl", type=Path, default=XL)
    parser.add_argument("--node", default="node")
    args = parser.parse_args()
    source = BINDINGS / "xbot.web/test/parity.xl"
    expected = dict(count="1", status=201, title="Shopping cart", clicks=1, edits=1,
                    checked=True, value="中文 xbot", width=800, height=600, shadow="ready",
                    strict="strict", mask="obscured", missing="absent")
    with workspace() as work:
        env = dict(os.environ, XLANG_PACKAGE_PATH=str(BINDINGS), TEMP=str(work), TMP=str(work),
                   TMPDIR=str(work), XCDP_BROWSER=str((args.browser or browser_path()).resolve()))

        def run(*command):
            subprocess.run(command, env=env, cwd=ROOT, timeout=240, check=True)

        run(args.xl, "check", source)
        exe = work / ("parity.exe" if os.name == "nt" else "parity")
        run(args.xl, "build", source, "-o", exe)
        with test_browser(env["XCDP_BROWSER"], work / "profile") as (child, port):
            version = None
            env["XCDP_TEST_PORT"] = port
            for name, command in [("reference", [args.node, ROOT / "tools/xbot_playwright_reference.cjs"]),
                                  ("jit", [args.xl, "run", source]), ("aot", [exe])]:
                target = work / (name + ".json")
                with test_site(1) as origin:
                    env.update(XBOT_WEB_RESULT=str(target), XBOT_WEB_ORIGIN=origin,
                               XCDP_TEST_OWNED="yes" if name == "aot" else "no")
                    run(*command)
                data = json.loads(target.read_text(encoding="utf-8"))
                product = data.pop("browser").split("/")[-1]
                if version is None:
                    version = product
                if version != product or data != expected:
                    raise AssertionError((name, version, product, data, expected))
                print(name, version, "matched", len(expected), "fields", flush=True)


if __name__ == "__main__":
    main()
