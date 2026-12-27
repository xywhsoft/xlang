"""Check both directions between the Python, C and xlang CBOR and MessagePack examples."""

import argparse
from hashlib import sha256
from importlib.metadata import version
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile


ROOT = Path(__file__).resolve().parents[3]
RUNTIME = ROOT / "release" / "win_x64"
FORMATS = {"cbor": "CBOR", "msgpack": "MessagePack"}


def digest(path):
    return sha256(path.read_bytes()).hexdigest()


def check(cli, packages, name, work):
    pkg = packages / name
    test = pkg / "test"
    examples = pkg / "examples"
    native = pkg / (name + "_native.c")
    dependency, expected = (test / "requirements-external.txt").read_text(encoding="utf-8-sig").strip().split("==")
    if version(dependency) != expected:
        raise ValueError(f"Install {dependency}=={expected} to run this fixture")
    env = dict(os.environ, XLANG_PACKAGE_PATH=str(packages), PYTHONDONTWRITEBYTECODE="1",
               PATH=str(cli.parent) + os.pathsep + os.environ["PATH"],
               TMP=str(work), TEMP=str(work), TMPDIR=str(work))
    work.mkdir()

    def inputs():
        return {f.relative_to(pkg).as_posix(): digest(f) for f in pkg.rglob("*") if f.is_file()}

    def call(*args):
        result = subprocess.run(args, env=env, cwd=work, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                                timeout=240, encoding="utf-8", errors="replace")
        if result.returncode or result.stderr:
            raise RuntimeError(f"{args} failed ({result.returncode})\n{result.stdout}{result.stderr}")
        return result.stdout.rstrip("\n")

    def run_pair(label, source, extra, paths):
        image = work / (label + (".exe" if os.name == "nt" else ""))
        if source.suffix == ".xl":
            call(cli, "check", source)
        jit = call(cli, "run", source, *extra, "--", paths[0])
        call(cli, "build", source, *extra, "-o", image)
        standalone = call(image, paths[1])
        if jit != standalone:
            raise ValueError(f"{source} JIT and standalone output differ")
        return jit

    previous = inputs()
    wires = {}
    for lang in ("c", "xl"):
        source = examples / (name + ("_c.c" if lang == "c" else ".xl"))
        # Both C writers already include the native implementation.
        paths = [work / (lang + mode + ".bin") for mode in ("-jit", "-exe")]
        run_pair("write-" + lang, source, [], paths)
        if not paths[0].stat().st_size or digest(paths[0]) != digest(paths[1]):
            raise ValueError(f"{source} produced different payloads")
        wires[lang] = paths[0]

    if digest(wires["c"]) != digest(wires["xl"]):
        raise ValueError("C and xlang produced different payloads")
    fixture = work / "python.bin"
    oracle = call(sys.executable, "-B", test / "check_external.py", wires["c"], wires["xl"], fixture)
    if not oracle.endswith("write/read fixture: PASS"):
        raise ValueError(oracle)
    original = digest(fixture)
    for lang, ext, extra in [("XLang", ".xl", []), ("C", "_c.c", [native])]:
        source = test / ("external_python" + ext)
        result = run_pair("read-" + lang, source, extra, [fixture, fixture])
        if result != f"Python to {lang} {FORMATS[name]}: PASS" or digest(fixture) != original:
            raise ValueError(f"Unexpected {source} result {result!r}")
    if previous != inputs():
        raise ValueError(f"Package {name} changed during verification")
    return {"dependency": dependency, "version": expected, "toPython": digest(wires["xl"]), "fromPython": original}


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cli", type=Path, default=RUNTIME / "xl.exe")
    parser.add_argument("--packages", type=Path, default=RUNTIME / "extlibs")
    parser.add_argument("--package", choices=FORMATS, action="append")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="codec-interop-") as scratch:
        results = {n: check(args.cli.resolve(), args.packages.resolve(), n, Path(scratch) / n)
                   for n in args.package or FORMATS}
    print(json.dumps(results, sort_keys=True))
