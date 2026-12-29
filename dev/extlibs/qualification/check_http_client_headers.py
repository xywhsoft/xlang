"""Compile the legacy client against the public xhttp layout without the retired header."""
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[3]
RUNTIME = ROOT / "release" / ("win_x64" if os.name == "nt" else "linux_x64")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--runtime", type=Path, default=RUNTIME)
    parser.add_argument("--provider", type=Path, help="Optional read-only xhttp package for header compatibility")
    parser.add_argument("--cc", default=os.environ.get("CC", "gcc"))
    args = parser.parse_args()
    runtime = args.runtime.resolve()
    packages = runtime / "extlibs"
    modules = set()
    seen = set()

    with tempfile.TemporaryDirectory(prefix="xhttp-client-") as folder:
        work = Path(folder)

        def collect(name):
            if name in seen:
                return
            seen.add(name)
            provider = name == "xhttp"
            package = args.provider if provider and args.provider else packages / name
            config = json.loads((package / "xlang.package.json").read_bytes())
            modules.update(config["artifact"].get("xrtModules", ()))
            for dependency in config.get("dependencies", ()):
                collect(dependency["name"])
            if provider:
                # Some installations still ship the old entry point beside the public header.
                shutil.copytree(package / "include", work / name / "include",
                                ignore=shutil.ignore_patterns("xhttp_package.h"))
                shutil.copytree(package / "vendor", work / name / "vendor")
            else:
                shutil.copytree(package / "include", work / name / "include")

        collect("xhttp.client")
        source = work / "use_client.c"
        source.write_text('#include "xhttp.client/include/xhttp_client_package.h"\n', encoding="ascii")
        flags = ["-std=c11", "-Wall", "-Wextra", "-Werror", "-fsyntax-only"]
        flags += ["-D" + module for module in sorted(modules)]
        flags += ["-I" + str(path) for path in (ROOT / "lib/xrt", ROOT / "lib/xruntime", runtime / "include")]
        env = dict(os.environ, TMP=folder, TEMP=folder, TMPDIR=folder)
        subprocess.run([args.cc, *flags, source], env=env, check=True, timeout=240)
    print("xhttp.client public provider headers: PASS")


if __name__ == "__main__":
    main()
