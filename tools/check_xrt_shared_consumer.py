"""Build a standalone XRT extension consumer, call twice and check the modules unloaded."""

import argparse
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory

from check_xhttp_native import ENGINE_NAMES
from check_xhttp_policy import artifacts
from check_xjwt import ROOT, binary_imports, run, sha256


# An exported xlang function also returns zero when propagating an exception.
# Require a distinct result reached only after the contract finishes.
EXERCISE_OK = 0x584C
LOADER = f"EXERCISE_OK = {EXERCISE_OK}\n" + r"""
import _ctypes
import ctypes
import os
from pathlib import Path
import sys

shared = Path(sys.argv[1]).resolve()
providers = [Path(path).resolve() for path in sys.argv[2:]]
if sys.platform == 'win32':
    get_module = ctypes.WinDLL('kernel32').GetModuleHandleW
    get_module.argtypes = [ctypes.c_wchar_p]
    get_module.restype = ctypes.c_void_p
    def loaded(path):
        return bool(get_module(str(path)))
else:
    loader = ctypes.CDLL('libdl.so.2')
    loader.dlopen.argtypes = [ctypes.c_char_p, ctypes.c_int]
    loader.dlopen.restype = ctypes.c_void_p
    loader.dlclose.argtypes = [ctypes.c_void_p]
    loader.dlclose.restype = ctypes.c_int
    def loaded(path):
        handle = loader.dlopen(os.fsencode(path), os.RTLD_NOW | os.RTLD_NOLOAD)
        if handle:
            assert loader.dlclose(handle) == 0
        return bool(handle)

assert not any(loaded(path) for path in [shared, *providers])
artifact = ctypes.CDLL(str(shared))
assert all(loaded(path) for path in [shared, *providers])
for step, (name, expected) in enumerate((('exercise_xrt', EXERCISE_OK), ('exercise_xrt', EXERCISE_OK),
                                         ('xl_script_module_unit_checked', 1)), 1):
    call = getattr(artifact, name)
    call.argtypes = []
    call.restype = ctypes.c_int
    actual = call()
    if actual != expected:
        if name == 'exercise_xrt' and actual == 0:
            report = getattr(artifact, 'xl_script_print_uncaught', None)
            if report is not None:
                report.argtypes = []
                report.restype = None
                report()
        raise RuntimeError(f"step {step}: {name} returned {actual}, expected {expected}")
if sys.platform == 'win32':
    retire = artifact.xl_script_runtime_retire_checked
    retire.argtypes = []
    retire.restype = ctypes.c_int
    assert retire() == 1
    assert retire() == 1
    _ctypes.FreeLibrary(artifact._handle)
else:
    _ctypes.dlclose(artifact._handle)
assert not any(loaded(path) for path in [shared, *providers])
print('shared consumer and selected providers physically unloaded')
"""


def exercise_module(image, deps, env, expected, timeout=180, *, failure_path=None):
    """Keep the native exit status and both streams if a loader dies during retirement."""
    folder = image.parent
    command = [sys.executable, "-I", "-X", "faulthandler", "-c", LOADER, image, *deps]
    try:
        proc = subprocess.run(command, cwd=folder, env=env, capture_output=True, timeout=timeout)
        code, stdout, stderr = proc.returncode, proc.stdout, proc.stderr
    except subprocess.TimeoutExpired as exc:
        # TimeoutExpired exposes bytes, including incomplete lines.
        code, stdout, stderr = None, exc.stdout or b"", exc.stderr or b""
    output = stdout.decode("utf8", errors="replace").strip()
    complete = "shared consumer and selected providers physically unloaded"
    # The loader and the consumer buffer stdout separately. The completion
    # line can precede the program output. Preserve the program's line order.
    lines = output.splitlines()
    if code == 0 and lines.count(complete) == 1:
        lines.remove(complete)
        if lines == expected.splitlines() * 2:
            return output

    status = None if code is None else f"0x{code & 0xffffffff:08X}"
    failure = dict(exitCode=code, statusHex=status, timedOut=code is None, timeoutSeconds=timeout,
                   files={path.name: sha256(path) for path in [image, *deps]},
                   harnessSha256=sha256(Path(__file__)), loader=LOADER,
                   stdout=stdout.decode("utf8", errors="replace"), stderr=stderr.decode("utf8", errors="replace"),
                   expected=[expected, expected, complete])
    report = failure_path if failure_path is not None else folder / "loader-failure.json"
    report.parent.mkdir(parents=True, exist_ok=True)
    report.write_text(json.dumps(failure, indent=2) + "\n", encoding="utf8", newline="\n")
    cause = "timeout" if code is None else f"exit {code} ({status})" if code else "unexpected output"
    raise RuntimeError(f"{folder.name} shared consumer failed: {cause}, see {report}")


def shared_entry(program):
    signature = "func main(...) as int"
    if program.count(signature) != 1:
        raise ValueError("use a self-contained contract with one successful return")
    before, _, body = program.partition(signature)
    # An int helper or a nested thread can also return zero. Only change
    # the final statement immediately before the top-level end of main.
    stop = re.search(r"^end[ \t]*$", body, re.M)
    success = re.search(r"^[ \t]+return 0[ \t]*\n\Z", body[:stop.start()], re.M) if stop else None
    if not success:
        raise ValueError("expected a final return 0 in main")
    # The loader needs a stable C symbol, but a test can already have an
    # exercise() helper. Give the generated xlang declaration a free name.
    identifiers = set(re.findall(r"\b\w+\b", program))
    name = "exercise"
    suffix = 0
    while name in identifiers:
        suffix += 1
        name = f"exercise{suffix}"
    return (before + f'export "exercise_xrt" func {name}() as c_int' + body[:success.start()]
            + success.group().replace("return 0", f"return c_int({EXERCISE_OK})") + body[success.end():])


def dependency_names(source_root, installed, additional=()):
    """Collect transitive providers in dependency order for the shared loader."""
    active, ordered = set(), {}

    def visit(name):
        if name in active or not re.fullmatch(r"[a-z][a-z0-9_-]*", name):
            raise ValueError(f"invalid or cyclic provider dependency {name}")
        if name in ordered:
            return
        active.add(name)
        expected = source_root.parent / name / "xlang.package.json"
        actual = installed.parent / name / "xlang.package.json"
        source = json.loads(expected.read_bytes())
        package = json.loads(actual.read_bytes())
        if (source["name"] != name or package["name"] != name
                or source.get("dependencies", []) != package.get("dependencies", [])):
            raise ValueError(f"restage the dependencies of {name}")
        for item in source.get("dependencies", []):
            visit(item["name"])
        active.remove(name)
        ordered[name] = None

    # A program can import optional peers that the base package does not need.
    for name in additional:
        visit(name)
    visit(source_root.name)
    del ordered[source_root.name]
    return list(ordered)


def stage_fixtures(program, out, source_root, installed, dependencies):
    """Follow test and lesson imports, keeping paths relative to each importer."""
    identity = "examples/learn/stdlib/21-tls/tls_lesson_identity.xl"
    imports = re.compile(r'^(?:from|import) "([^"\r\n]+\.xl)"', re.M)
    pending = [(Path(source_root.name, "test"), program)]
    selected = {}
    needs_identity = False
    while pending:
        folder, text = pending.pop()
        for name in imports.findall(text):
            if name == "../../../../" + identity and len(folder.parts) == 2:
                needs_identity = True
                continue
            if re.fullmatch(r"(?:\./(?:fixtures/)?)?[\w-]+\.xl", name):
                relative = folder / name
            else:
                match = re.fullmatch(r"\.\./(?:\.\./([\w-]+)/)?examples/((?:fixtures/)?[\w-]+\.xl)", name)
                if not match or len(folder.parts) != 2 or (match[1] and match[1] not in dependencies):
                    raise ValueError(f"unexpected shared fixture import {name}")
                relative = Path(match[1] or folder.parts[0], "examples", match[2])
            if relative in selected:
                continue
            package, kind = relative.parts[:2]
            if relative.name.lower() == "consumer.xl" and relative.parent.name == "test":
                raise ValueError(f"shared fixture conflicts with generated entry {name}")
            original = source_root.parent / relative
            source = original if kind == "test" else installed.parent / relative
            origin = installed.parent if kind == "examples" else source_root.parent
            for path, root in ((original, source_root.parent), (source, origin)):
                if not path.resolve().is_relative_to((root / package / kind).resolve()):
                    raise ValueError(f"shared fixture outside {kind} root {name}")
            digest = sha256(original)
            if sha256(source) != digest:
                raise ValueError(f"restage the shared fixture {relative}")
            selected[relative] = (source, digest)
            pending.append((relative.parent, source.read_text(encoding="utf8")))

    # A nested helper can also import the course identity. Decide the mirror
    # depth after discovering the graph, never joining unchecked '..' paths.
    bindings = out / "inputs/lib/bindings" if needs_identity else out / "inputs"
    entry = out / "consumer.xl"
    if selected or needs_identity:
        entry = bindings / source_root.name / "test/consumer.xl"
        entry.parent.mkdir(exist_ok=True, parents=True)
    copies = {bindings / path: pair for path, pair in selected.items()}
    if needs_identity:
        copies[out / "inputs" / identity] = (ROOT / identity, sha256(ROOT / identity))
    fixtures = {}
    for target, (source, digest) in copies.items():
        target.parent.mkdir(exist_ok=True, parents=True)
        shutil.copyfile(source, target)
        fixtures[target.resolve()] = digest
    return entry, fixtures


def verify(xl, out, package, case, expected, *, additional=()):
    source_root = ROOT / "lib/bindings" / package
    test = source_root / "test" / (case + ".xl")
    installed = xl.parent / "extlibs" / package
    if package == "xmqtt":
        from stage_xmqtt_native import check_native_header
        check_native_header(installed)
    providers = artifacts(installed)
    out.mkdir(parents=True)
    program = test.read_text(encoding="utf8")
    dependencies = dependency_names(source_root, installed, additional)
    with TemporaryDirectory(dir=out, prefix="sources-") as inputs:
        entry, fixtures = stage_fixtures(program, Path(inputs), source_root, installed, dependencies)
        entry.write_text(shared_entry(program), encoding="utf8", newline="\n")
        manifest = json.loads((source_root / "xlang.package.json").read_bytes())
        peers = {name: artifacts(installed.parent / name) for name in dependencies}
        sources = [*(Path(src) for src in manifest["artifact"]["xlSources"]), Path(f"vendor/{package}.h")]
        env = dict(os.environ)
        env.pop("XLANG_PACKAGE_PATH", None)
        windows = os.name == "nt"
        results = dict(compilerSha256=sha256(xl), testSha256=sha256(test), moduleSourceSha256=sha256(entry),
                       harnessSha256=sha256(Path(__file__)), variants={})
        for mode in ("static", "dynamic"):
            with TemporaryDirectory(dir=out, prefix=mode + "-") as scratch:
                target = Path(scratch)
                active = dict(env, TEMP=scratch, TMP=scratch, TMPDIR=scratch)
                proof = target / "inputs.json"
                image = target / ("consumer.dll" if windows else "consumer.so")
                run([xl, "build", entry, "--shared", "--native-linkage", mode, "--input-report", proof, "-o", image],
                    target, active, timeout=360)
                traced = json.loads(proof.read_bytes())
                recorded = {Path(row["path"]).resolve(): row.get("sha256", "").lower() for row in traced["files"]}
                if (not traced["complete"] or traced.get("XLANG_PACKAGE_PATH")
                        or recorded.get(providers[mode]) != sha256(providers[mode])
                        or any(recorded.get(peer[mode]) != sha256(peer[mode]) for peer in peers.values())
                        or recorded.get(entry) != sha256(entry)
                        or any(recorded.get(path) != digest for path, digest in fixtures.items())
                        or any(recorded.get(installed / path) != sha256(source_root / path) for path in sources)):
                    raise ValueError(f"unexpected {mode} shared inputs")
                imports = binary_imports(image, target, active, run)
                names = {lib.lower() for lib in imports}
                libraries = [peer["dynamic"] for peer in (*peers.values(), providers)]
                expected_names = {lib.name.lower() for lib in libraries}
                if ENGINE_NAMES.intersection(names) or names & expected_names != (expected_names if mode == "dynamic" else set()):
                    raise ValueError(f"unexpected {mode} shared imports: {imports}")
                deps = []
                if mode == "dynamic":
                    for provider in libraries:
                        shutil.copy2(provider, target)
                        deps.append(target / provider.name)
                    if not windows:
                        active["LD_LIBRARY_PATH"] = str(target)
                output = exercise_module(image, deps, active, expected,
                                         failure_path=out / mode / "loader-failure.json")
                results["variants"][mode] = dict(imports=imports, imageSha256=sha256(image), inputsSha256=sha256(proof),
                                                providerSha256=sha256(providers[mode]), output=output.splitlines())
                if peers:
                    results["variants"][mode]["dependencySha256"] = {key: sha256(v[mode]) for key, v in peers.items()}
                print(package, mode, "called twice and unloaded")
    (out / "report.json").write_text(json.dumps(results, indent=2) + "\n", encoding="utf8")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ("xl", "out"):
        parser.add_argument("--" + arg, type=Path, required=True)
    for arg in ("package", "case", "expected"):
        parser.add_argument("--" + arg, required=True)
    parser.add_argument("--also", action="append", default=[],
                        help="additional package directly imported by the test, repeat for more")
    args = parser.parse_args()
    try:
        verify(args.xl.resolve(), args.out.resolve(), args.package, args.case, args.expected, additional=args.also)
    except (OSError, KeyError, ValueError, RuntimeError, subprocess.TimeoutExpired) as error:
        parser.exit(1, f"shared extension verification failed: {error}\n")
