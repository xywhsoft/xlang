"""Pack source candidates, resolve them offline and run a standalone device project."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess

from check_xcdp import BINDINGS, XL, browser_path, workspace


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--browser", type=Path)
    parser.add_argument("--xl", type=Path, default=XL)
    parser.add_argument("--out", type=Path, help="keep verified archives in a new local directory")
    options = parser.parse_args()
    if options.out and options.out.exists():
        parser.error("--out must be a new directory")
    with workspace() as temp:
        catalog = temp / "packages"
        catalog.mkdir()
        project = temp / "project"
        project.mkdir()
        env = dict(os.environ, XLPM_CACHE=str(temp / "cache"), TEMP=str(temp), TMP=str(temp),
                   TMPDIR=str(temp), XCDP_BROWSER=str((options.browser or browser_path()).resolve()))
        env.pop("XLANG_PACKAGE_PATH", None)

        def run(*args):
            job = subprocess.run(args, cwd=project, env=env, timeout=360, capture_output=True)
            if job.returncode:
                print((job.stdout + job.stderr).decode("utf-8", errors="replace")[-1800:])
                job.check_returncode()
            return job.stdout.decode("utf-8")

        xl = options.xl.resolve(strict=True)
        digests = {}
        for name in ["xcdp", "xbot.web", "xbot"]:
            package = BINDINGS / name
            manifest = json.loads((package / "xlang.package.json").read_text(encoding="utf-8"))
            path = catalog / f"{name}-{manifest['version']}.xlpkg"
            info = json.loads(run(xl, "pm", "pack", package, "--out", path))
            digests[name] = hashlib.sha256(path.read_bytes()).hexdigest()
            assert info["sha256"] == digests[name] and info["native"] == (name == "xbot"), info
            assert set(manifest["artifact"]["xlSources"]).issubset(info["files"])
            print(path.name, digests[name], flush=True)
        (project / "main.xlp").write_text(json.dumps({
            "format": "xlang-project-1", "kind": "exe", "entry": "main.xl"
        }), encoding="utf-8")
        shutil.copyfile(BINDINGS / "xbot.web/examples/device.xl", project / "main.xl")
        # Pin the protocol package explicitly. Otherwise an SDK that already
        # ships xcdp can satisfy the transitive dependency instead of the archive.
        run(xl, "pm", "add", "xcdp", "--source", catalog, "--offline")
        run(xl, "pm", "add", "xbot.web", "--source", catalog, "--offline")
        # This native package was just built from the repository's xbot sources.
        run(xl, "pm", "add", "xbot", "--source", catalog, "--offline", "--allow-native")
        run(xl, "pm", "restore", "--locked", "--offline", "--allow-native")
        lock = json.loads((project / "main.xlp.lock.json").read_text(encoding="utf-8"))["targets"]["win_x64"]
        for name, digest in digests.items():
            assert lock[name]["source"] == "local" and lock[name]["sha256"] == digest, lock[name]
        assert lock["stb_image"]["source"] == "sdk"
        run(xl, "check", "main.xlp")
        exe = project / "device.exe"
        run(xl, "build", "main.xlp", "-o", exe)
        for command in ([xl, "run", "main.xlp"], [exe]):
            result = run(*command)
            assert "800 600" in result and "你好，xbot" in result, result
            assert not list(temp.glob("xbot-web-*"))
            print("installed project ok", command[0], flush=True)
        if options.out:
            options.out.mkdir(parents=True)
            for archive in catalog.glob("*.xlpkg"):
                shutil.copyfile(archive, options.out / archive.name)
            print(options.out.resolve())


if __name__ == "__main__":
    main()
