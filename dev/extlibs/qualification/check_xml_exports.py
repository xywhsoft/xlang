"""Apply the XML type candidate only to private test copies. Never run negative cases."""

import argparse
from concurrent.futures import ThreadPoolExecutor
import os
from pathlib import Path
import shutil
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[3]
PACKAGE_NAMES = {"dom": "Node", "etree": "Element", "sax": "Reader"}
PATCH = ROOT / "dev/extlibs/xml-public-types/candidate.patch"
PRIVATE = "private class member is not accessible"


def prepare(runtime, work):
    for name in ("_expat", *("xml." + kind for kind in PACKAGE_NAMES)):
        shutil.copytree(runtime / "extlibs" / name, work / "extlibs" / name)
    # Keep Git discovery in the isolated directory, even inside a checkout.
    env = dict(os.environ, GIT_CEILING_DIRECTORIES=str(work.parent))
    for key in ("GIT_DIR", "GIT_WORK_TREE", "GIT_INDEX_FILE"):
        env.pop(key, None)
    for options in (["--check"], []):
        subprocess.run(["git", "-c", "core.autocrlf=false", "apply", *options, PATCH],
                       cwd=work, env=env, check=True)
    return work / "extlibs"


def deny_unsafe_construction(cli, packages, work, env):
    negatives = []
    for kind, name in PACKAGE_NAMES.items():
        source = work / f"reject_{kind}.xl"
        # A typed parameter avoids a second, unrelated int-to-pointer error.
        source.write_text(f"import xml.{kind} as api\n"
                          "func attempt(point handle)\n"
                          f"    auto instance = api.{name}(handle)\nend\n", encoding="utf-8")
        negatives.append((source, PRIVATE))
    negatives.append((packages / "xml.etree/test/constructor_access_negative.xl", PRIVATE))
    for kind, filename, member in (("dom", "private_native_negative", "createElementNative"),
                                   ("dom", "private_pointer_negative", "appendChildNative"),
                                   ("etree", "private_native_negative", "setTextNative"),
                                   ("etree", "private_pointer_negative", "nameNative")):
        negatives.append((packages / f"xml.{kind}/test/{filename}.xl", member))
    errors = []
    for source, message in negatives:
        result = subprocess.run([cli, "check", source], cwd=work, env=env, capture_output=True,
                                timeout=120, encoding="utf-8", errors="replace")
        diagnostic = result.stderr + result.stdout
        if result.returncode != 1 or "[sem]" not in diagnostic or message not in diagnostic:
            errors.append(f"{source.name} expected {message!r}, exit {result.returncode}\n{diagnostic[:360]}")
    if errors:
        raise SystemExit("XML access checks failed before execution\n" + "\n".join(errors))
    print(f"PASS {len(negatives)} compile-only access checks", flush=True)


def positives(runtime, packages):
    for kind, name in PACKAGE_NAMES.items():
        package = packages / ("xml." + kind)
        yield ROOT / f"dev/extlib_blockers/xml_{kind}_{name.lower()}_type.xl"
        for case in ("boundaries", "allocations"):
            yield package / "test" / (case + ".xl")
        yield from sorted((package / "examples").glob("*.xl"))
        yield ROOT / f"test/cases/extlib_xml_{kind}.xl"
        yield runtime / f"examples/extlibs/data_format/xml_{kind}.xl"
    yield ROOT / "test/cases/extlib_xml_tree_interop.xl"


def verify(cli, runtime, work, jobs):
    packages = prepare(runtime, work)
    env = dict(os.environ, XLANG_PACKAGE_PATH=str(packages), TMP=str(work), TEMP=str(work), TMPDIR=str(work))
    deny_unsafe_construction(cli, packages, work, env)

    def check(source):
        with tempfile.TemporaryDirectory(prefix="xml-case-", dir=work) as path:
            check_case(source, Path(path))

    def check_case(source, out):
        target = out / ("case.exe" if os.name == "nt" else "case")
        settings = dict(env, TMP=str(out), TEMP=str(out), TMPDIR=str(out))

        def invoke(*command):
            result = subprocess.run(command, cwd=out, env=settings, capture_output=True, timeout=240)
            if result.returncode or result.stderr:
                raise RuntimeError(f"{source} failed {command}: exit {result.returncode}, "
                                   f"{(result.stderr + result.stdout)[:700]!r}")
            return result.stdout.replace(b"\r\n", b"\n")

        invoke(cli, "check", source)
        expected = invoke(cli, "run", source)
        invoke(cli, "build", source, "-o", target)
        actual = invoke(target)
        if actual != expected:
            raise RuntimeError(f"{source}: JIT {expected[:280]!r} vs executable {actual[:280]!r}")
        print("PASS", source.name, flush=True)

    files = list(positives(runtime, packages))
    with ThreadPoolExecutor(jobs) as pool:
        list(pool.map(check, files))
    print(f"PASS {len(files)} XML candidate cases")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--runtime", type=Path, default=ROOT / ("release/win_x64" if os.name == "nt" else "release/linux_x64"))
    parser.add_argument("--cli", type=Path, required=True)
    parser.add_argument("--jobs", type=int, choices=(1, 2), default=1)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="xml-types-") as directory:
        verify(args.cli.resolve(), args.runtime.resolve(), Path(directory), args.jobs)
