"""Restore matched xws packages and compare Writer on loopback against C."""

import argparse
import json
import os
from pathlib import Path
import shutil
from statistics import median
import tarfile
import zipfile

from check_xhttp_native import ENGINE_NAMES
from check_xhttp_policy import artifacts
from check_xjwt import ROOT, binary_imports, run, sha256

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--xl", required=True, type=Path)
parser.add_argument("--out", required=True, type=Path)
args = parser.parse_args()
runtime = args.xl.resolve().parent
out = args.out.resolve()

out.mkdir(parents=True)
windows = os.name == "nt"
products = ("xhttp", "xhttp-policy", "xhttp-client", "xws", "xws-client")
bundle_path = out / ("xws-writer-win-x64.zip" if windows else "xws-writer-linux-x64.tar.gz")
restored = out / "extlibs"
packages = runtime / "extlibs"
files = sorted(file for name in products for file in (packages / name).rglob("*") if file.is_file())
if windows:
    with zipfile.ZipFile(bundle_path, "w", compression=zipfile.ZIP_DEFLATED) as bundle:
        for file in files:
            bundle.write(file, file.relative_to(packages))
    with zipfile.ZipFile(bundle_path) as bundle:
        bundle.extractall(restored)
else:
    with tarfile.open(bundle_path, "w:gz") as bundle:
        for name in products:
            bundle.add(packages / name, arcname=name)
    with tarfile.open(bundle_path) as bundle:
        bundle.extractall(restored, filter="data")
restored_files = {file.relative_to(restored).as_posix(): sha256(file) for file in restored.rglob("*") if file.is_file()}
assert restored_files == {file.relative_to(packages).as_posix(): sha256(file) for file in files}
shutil.copytree(runtime / "include", out / "include")
for name in ("xl.exe", "xl.dll", "xlc.dll") if windows else ("xl", "libxl.so", "libxlc.so"):
    shutil.copy2(runtime / name, out / name)
compiler = out / ("xl.exe" if windows else "xl")
env = dict(os.environ)
env.pop("XLANG_PACKAGE_PATH", None)
providers = {name: artifacts(restored / name) for name in products}
report = {"archive": str(bundle_path), "sha256": sha256(bundle_path),
          "restoredFileCount": len(restored_files), "variants": {}}
(out / "restored-files.json").write_text(json.dumps(restored_files, indent=2) + "\n", encoding="utf-8")
report["restoredFilesSha256"] = sha256(out / "restored-files.json")
bench = ROOT / "lib/bindings/xws-client/bench"
for mode in ("static", "dynamic"):
    lane = out / mode
    lane.mkdir()
    active = dict(env)
    if mode == "dynamic":
        for choices in providers.values():
            image = choices[mode]
            shutil.copy2(image, lane / image.name)
        if not windows:
            active["LD_LIBRARY_PATH"] = str(lane)
    names = {choices["dynamic"].name.lower() for choices in providers.values()}
    entries = {}
    for name, source, extra in (
        ("send_fragments", restored / "xws-client/examples/send_fragments.xl", []),
        ("writer_workload", bench / "writer_workload.xl",
         [bench / "writer_reference.c", "--inc-path", bench, "--inc-path", restored / "xws/include"]),
    ):
        image = lane / (name + (".exe" if windows else ""))
        proof = lane / f"{name}-inputs.json"
        run([compiler, "build", source, *extra, "--native-linkage", mode, "--input-report", proof, "-o", image],
            lane, env, timeout=150)
        inputs = json.loads(proof.read_bytes())
        recorded = {Path(row["path"]).resolve(): row.get("sha256", "").lower() for row in inputs["files"]}
        assert inputs["complete"] and not inputs.get("XLANG_PACKAGE_PATH")
        assert all(recorded[choices[mode].resolve()] == sha256(choices[mode]) for choices in providers.values())
        imports = binary_imports(image, lane, env, run)
        actual = {lib.lower() for lib in imports}
        assert not ENGINE_NAMES.intersection(actual) and actual.intersection(names) == (names if mode == "dynamic" else set())
        result = {"imageSha256": sha256(image), "inputsSha256": sha256(proof), "imports": imports}
        if name == "send_fragments":
            result["stdout"] = run([image], lane, active, "hello, WebSocket", timeout=30)
        else:
            observations = {phase: {"c": [], "xlang": []} for phase in ("cold", "warm")}
            raw = []
            for iteration in range(9):
                order = ("c", "xlang") if iteration % 2 == 0 else ("xlang", "c")
                for kind in order:
                    stdout = run([image, kind, "120"], lane, active, timeout=40)
                    raw.append({"pair": iteration + 1, "kind": kind, "stdout": stdout})
                    rows = stdout.splitlines()
                    assert len(rows) == 2, rows
                    for phase, count, row in zip(observations, (1, 120), rows):
                        measured, seconds, alloc, realloc = row.split()
                        assert int(measured) == count
                        observations[phase][kind].append((float(seconds) * 1e6 / count, int(alloc) / count, int(realloc) / count))
            data_path = lane / "samples.json"
            data_path.write_text(json.dumps(raw, indent=2) + "\n", encoding="utf-8")
            result["samplesSha256"] = sha256(data_path)
            result["measurements"] = {phase: {
                    kind: {"samples": len(rows), "medianMicrosecondsPerMessage": median(r[0] for r in rows),
                           "microsecondsRange": [min(r[0] for r in rows), max(r[0] for r in rows)],
                           "medianAllocationsPerMessage": median(r[1] for r in rows),
                           "allocationRange": [min(r[1] for r in rows), max(r[1] for r in rows)],
                           "medianReallocationsPerMessage": median(r[2] for r in rows)}
                    for kind, rows in columns.items()} for phase, columns in observations.items()}
        entries[name] = result
        print(mode, name, result.get("measurements", result.get("stdout")), flush=True)
    report["variants"][mode] = entries
(out / "report.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
