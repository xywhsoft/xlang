"""Verify exact trimmed XRT object selection and the source fallback in a Windows compiler."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def run(command, folder, packages=None):
    env = dict(os.environ)
    env.pop("XLANG_PACKAGE_PATH", None)
    if packages:
        env["XLANG_PACKAGE_PATH"] = str(packages)
    result = subprocess.run(command, cwd=folder, env=env, capture_output=True, timeout=120)
    if result.returncode:
        raise RuntimeError(f"{command}: {result.returncode}\n{(result.stdout + result.stderr)[-1200:]!r}")
    return (result.stdout + result.stderr).decode("utf-8", "replace").strip()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    xl, out = args.xl.resolve(), args.out.resolve()
    root = Path(__file__).resolve().parents[1]
    out.mkdir(parents=True)
    hello = out / "hello.xl"
    hello.write_text('println("hello")\n', encoding="utf-8")
    other = out / "other.xl"
    other.write_text('assert json.valid("[1,2]")\nprintln("valid")\n', encoding="utf-8")
    json_file = root / "release/win_x64/examples/stdlib/text/stdlib_json.xl"
    # Older shells expose section GC only through package nativeLink.
    # A declaration-free import keeps the generated console unit identical.
    package = out / "packages/profiles_gc"
    package.mkdir(parents=True)
    (package / "features.xl").write_text("// Link flags only\n", encoding="utf-8")
    manifest = dict(format="xlang-package-1", name=package.name, version="1.0.0", abiVersion="1",
                    artifact=dict(kind="source", xlSources=["features.xl"],
                                  nativeLink=dict(functionSections=True, dataSections=True, gcSections=True)),
                    dependencies=[], links=[], loadlibs=[])
    (package / "xlang.package.json").write_text(json.dumps(manifest), encoding="utf-8")
    sectioned = out / "sectioned.xl"
    sectioned.write_text('import profiles_gc\nprintln("hello")\n', encoding="utf-8")
    rows = []
    cases = [
            ("console", hello, [], "console", "hello"),
            ("json", json_file, [], "json-files", "json=ok"),
            ("unlisted", other, [], None, "valid"),
            ("gc", sectioned, [], None, "hello"),
            ("includes", hello, ["--inc-path", out], None, "hello")]
    if "--gc-sections" in run([xl, "--help"], out):
        cases.append(("gc-cli", hello, ["--gc-sections"], None, "hello"))
    for label, source, flags, profile, expected in cases:
        folder = out / label
        folder.mkdir()
        binary = folder / "standalone.exe"
        log = run([xl, "build", source, *flags, "--save-temps", "-o", binary], folder,
                  package.parent if source == sectioned else None)
        marker = "temporary files kept: "
        if marker not in log:
            raise ValueError(log)
        saved = Path(log.split(marker)[-1].splitlines()[0]).resolve(strict=True)
        if (saved.parent != (xl.parent / "tmp").resolve() or
                not re.fullmatch(r"xl6_build_\d+_\d+_\d+", saved.name)):
            raise ValueError(f"unexpected temporary directory: {saved}")
        # Keep this invocation's --save-temps evidence with the test report.
        saved = Path(shutil.move(saved, folder / "temps"))
        unit = saved / "xl6_xrt_impl.c"
        implementation = unit.read_text(encoding="utf-8")
        record = saved / "xl6_xrt_object.txt"
        if bool(profile) != record.is_file():
            raise ValueError(f"{label}: unexpected XRT selection")
        if label in ("gc", "gc-cli", "includes") and digest(unit) != rows[0]["implementation"]:
            raise ValueError(f"{label}: fallback test unexpectedly changed the console implementation")
        if profile:
            recipe = root / "tools/xrt-profiles" / (profile + ".c")
            key = hashlib.sha256(implementation.encode()).hexdigest()
            if implementation != recipe.read_text(encoding="utf-8") or (
                    record.read_text().strip() != f"__xl_objects/trimmed-native/{key}.o"):
                raise ValueError(f"{label}: object does not match generated implementation")
        if not run([binary], folder).endswith(expected):
            raise ValueError(f"{label}: bad standalone output")
        if not flags and source != sectioned and not run([xl, "run", source], folder).endswith(expected):
            raise ValueError(f"{label}: bad JIT output")
        rows.append(dict(case=label, profile=profile, binary=digest(binary), implementation=digest(unit)))
        print(label, profile or "source", "ok", flush=True)
    report = dict(compiler=digest(xl.parent / "xlc.dll"), cases=rows)
    (out / "profiles.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
