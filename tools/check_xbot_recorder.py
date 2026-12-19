"""Record a local form, compile the generated xlang and replay in a new browser."""
import argparse
import os
from pathlib import Path
import subprocess

from check_xcdp import BINDINGS, ROOT, XL, browser_path, workspace


REPLAY = """
async func verifyReplay()
    auto browser = await Browser.launch(env.get("XCDP_BROWSER") ?? "")
    try
        auto context = await browser.newContext()
        auto page = await context.newPage(800, 600)
        await openForm(page)
        array<string> inputs = ["新值"]
        await replay(page, inputs)
        await expect(page.getByLabel("Name")).toHaveValue("新值")
        await expect(page.getByTestId("accept")).toBeChecked()
        await expect(page.locator("output")).toHaveText("done")
        await expect(page.getByPlaceholder("never-export")).toHaveValue("")
        println("generated replay ok")
    finally
        await browser.close()
    end
end

await verifyReplay()
"""


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--browser", type=Path)
    parser.add_argument("--xl", type=Path, default=XL)
    parser.add_argument("--jit-only", action="store_true")
    args = parser.parse_args()
    original = BINDINGS / "xbot.web/test/recorder.xl"
    fixture = original.read_text(encoding="utf-8").split("async func verify()", 1)[0]
    with workspace() as work:
        snippet = work / "actions.xl"
        env = dict(os.environ, XLANG_PACKAGE_PATH=str(BINDINGS), TEMP=str(work), TMP=str(work),
                   TMPDIR=str(work), XBOT_RECORDED_SOURCE=str(snippet),
                   XCDP_BROWSER=str((args.browser or browser_path()).resolve()))

        def run(*command):
            print("+", *command, flush=True)
            subprocess.run(command, cwd=ROOT, env=env, check=True, timeout=300)
            assert not list(work.glob("xbot-web-*"))

        def verify(source):
            run(args.xl, "check", source)
            run(args.xl, "run", source)
            if not args.jit_only:
                exe = work / (source.stem + (".exe" if os.name == "nt" else ""))
                run(args.xl, "build", source, "-o", exe)
                run(exe)

        verify(original)
        generated = snippet.read_text(encoding="utf-8")
        for expected in ("getByLabel", "getByRole", "getByTestId", "inputs[0]"):
            assert expected in generated
        replay = work / "replay.xl"
        replay.write_text(fixture + generated + REPLAY, encoding="utf-8")
        verify(replay)
    print("xbot.web recorder and replay ok")


if __name__ == "__main__":
    main()
