"""Run IDE form fixtures and replay their saved projects with static and dynamic XGE."""
import argparse
from collections import defaultdict
import csv
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess


IDE = Path(__file__).resolve().parents[1]
STATIC = "static/xge3/packages/_xge_native/native/libxge3_static.a"
DYNAMIC = "extlibs/_xge_native/native/xge3_host.dll"


def digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def check_library(report, library):
    data = json.loads(report.read_bytes())
    found = [f for f in data["files"] if Path(f["path"]).name == library.name]
    if len(found) != 1 or found[0]["sha256"] != digest(library):
        raise ValueError(f"Unexpected {library.name} in {report}")


def execute(args, cwd, env, log):
    with log.open("wb") as stream:
        result = subprocess.run(args, cwd=cwd, env=env, stdout=stream,
                                stderr=subprocess.STDOUT, timeout=1800,
                                creationflags=subprocess.CREATE_NO_WINDOW)
    if result.returncode:
        raise RuntimeError(f"Exit {result.returncode} from {args[0]}, see {log}")


def replay(runtime, project, source, marker, target, env):
    target.mkdir()
    logs = {}
    for kind, library in (("static", STATIC), ("dynamic", DYNAMIC)):
        folder = target / kind
        folder.mkdir()
        artifact = folder / "program.exe"
        report = folder / "inputs.json"
        execute([runtime / "xl.exe", "build", source, "--native-linkage", kind,
                 "--gc-sections", "--input-report", report, "-o", artifact],
                project, env, folder / "build.log")
        check_library(report, runtime / library)
        hosted = env.copy()
        hosted["PATH"] = str((runtime / library).parent) + os.pathsep + env["PATH"]
        execute([artifact], project, hosted, folder / "run.log")
        if marker.encode("utf-8") not in (folder / "run.log").read_bytes():
            raise ValueError(f"Missing {marker} for {source} with {kind} linkage")
        logs[kind] = digest(folder / "run.log")
    if logs["static"] != logs["dynamic"]:
        raise ValueError(f"Static and dynamic output differ for {source}, see {target}")
    return {"request": digest(source), "logs": logs, "marker": marker,
            "sameLog": True}


def sources(project):
    return {p.relative_to(project).as_posix(): digest(p) for p in project.rglob("*")
            if p.is_file() and p.suffix.lower() in {".xl", ".json", ".xlp", ".c"}
            and p.relative_to(project).parts[0] not in {"build", "release", ".xlang-ide"}}


def form_values(path):
    for node in json.loads(path.read_bytes())["nodes"]:
        for prop in node.get("properties", []):
            yield (node["type"], prop["id"]), prop["value"]


def compiled_forms(folder):
    """Only credit forms whose generated code was used by both builds."""
    for run in folder.glob("run-*"):
        inputs = []
        for kind in ("static", "dynamic"):
            report = json.loads((run / kind / "inputs.json").read_bytes())
            inputs.append({Path(f["path"]).resolve(): f["sha256"] for f in report["files"]
                           if f["path"].endswith(".designer.xl")})
        if inputs[0] != inputs[1]:
            raise ValueError(f"Different generated forms in {run}")
        for path in (folder / "project").glob("*.xform.json"):
            generated = path.with_name(path.name.removesuffix(".xform.json") + ".designer.xl").resolve()
            if generated in inputs[0]:
                if digest(generated) != inputs[0][generated]:
                    raise ValueError(f"Generated form changed after compilation: {generated}")
                yield path


def write_coverage(mapping, properties, gallery, forms, destination):
    """Join upstream rows with independent model, dialog and saved-form evidence."""
    with properties.open(encoding="utf-8-sig", newline="") as stream:
        rows = csv.reader(stream, delimiter="\t")
        next(rows)
        probes = {(control, key): list(map(int, values)) for control, key, *values in rows}
    routes = defaultdict(set)
    for line in (gallery / "check.log").read_text(encoding="utf-8-sig").splitlines():
        fields = line.split("\t")
        if fields[0] in {"OPENED", "CANCELLED", "UNCHANGED"}:
            routes[fields[0]].add(tuple(fields[1:]))
    defaults = dict(form_values(gallery / "project/PropertyRouting.xform.json"))
    saved, different, legacy = (defaultdict(set) for _ in range(3))
    for mode, paths in forms.items():
        for path in set(paths):
            for key, value in form_values(path):
                saved[key].add(mode)
                if defaults.get(key) != value:
                    different[key].add(mode)
                if mode in {"legacy-v1", "legacy-fill", "legacy-capacity", "uidesign-shell"} and path.name != "Aliases.xform.json":
                    legacy[key].add(mode)
    table = []
    with mapping.open(encoding="utf-8-sig", newline="") as stream:
        rows = csv.reader(stream, delimiter="\t")
        next(rows)
        for control, group, original, key, _, kind, custom, _ in rows:
            pair = (control, key)
            values = probes[pair]
            if values[0] != int(kind) or values[3] or max(values[1:]) != 2:
                raise ValueError(f"Unverified property {pair}")
            dialog = [int(pair in routes[name]) for name in ("OPENED", "CANCELLED", "UNCHANGED")]
            if group == "specific" and custom == "1":
                if not all(dialog) or values[5] != 2 or not different[pair]:
                    raise ValueError(f"Incomplete custom editor coverage for {pair}")
            cases = [" ".join(sorted(grouped[pair])) for grouped in (saved, different, legacy)]
            table.append([control, group, original, key, *values, *dialog, *cases])
    if not table:
        raise ValueError(f"No properties found in {mapping}")
    with destination.open("x", encoding="utf-8", newline="") as stream:
        writer = csv.writer(stream, delimiter="\t", lineterminator="\n")
        writer.writerow(("control group upstream ide kind emptyOrLow highOrText invalid namedSlot "
                         "sample opened cancelled unchanged savedInF5 differentFromGallery legacyFixture").split())
        writer.writerows(table)


def main():
    modes = sorted(set(re.findall(r'!strcmp\(argv\[3\],\s*"([^"]+)"\)',
                                  (IDE / "tests/form_view_test.c").read_text(encoding="utf-8"))))
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--tests", type=Path, required=True, help="Private test binary directory")
    parser.add_argument("--runtime", type=Path, default=IDE.parent / "release/win_x64")
    parser.add_argument("--out", type=Path, required=True, help="New evidence directory")
    parser.add_argument("--shell-source", type=Path, help="exercise.uidproj, overlap.json and sdk_preview.json")
    parser.add_argument("--mapping", type=Path, help="Generate coverage.tsv from an upstream mapping.tsv after a full run")
    parser.add_argument("--mode", action="append", choices=modes + ["properties", "codegen"])
    args = parser.parse_args()
    if args.mapping and args.mode:
        parser.error("--mapping requires all modes")
    selected = args.mode or ["properties", "codegen"] + modes
    runtime, tests, out = (p.resolve() for p in (args.runtime, args.tests, args.out))
    if "uidesign-shell" in selected and not args.shell_source:
        parser.error("--shell-source is needed by uidesign-shell")
    out.mkdir(parents=True)
    env = {k: v for k, v in os.environ.items() if not k.startswith(("XLANG_", "XL6_"))}
    env["PATH"] = str(runtime) + os.pathsep + env.get("PATH", "")
    report = {"runtime": {p: digest(runtime / p) for p in
                          ("xl.exe", "xlc.dll", "xge.dll", STATIC, DYNAMIC)}, "cases": {}}
    for mode in selected:
        base = out / mode
        project = base / "project"
        project.mkdir(parents=True)
        temp = base / "tmp"
        temp.mkdir()
        env.update(TEMP=str(temp), TMP=str(temp), TMPDIR=str(temp))
        if mode == "uidesign-shell":
            (project / "source").mkdir()
            for name in ("exercise.uidproj", "overlap.json", "sdk_preview.json"):
                shutil.copyfile(args.shell_source / name, project / "source" / name)
        exe = {"properties": "form_property_roundtrip_test.exe",
               "codegen": "form_codegen_test.exe"}.get(mode, "form_view_test.exe")
        command = [tests / exe]
        if exe == "form_view_test.exe":
            command.extend([project, runtime / "xl.exe", mode])
        print(mode, flush=True)
        log = base / ("properties.tsv" if mode == "properties" else "check.log")
        execute(command, runtime, env, log)
        saved = sources(project)
        # F5 uses a private temporary manifest. Use its terminal marker and
        # the original saved project, independent of the IDE build directory.
        runs = []
        for line in log.read_text(encoding="utf-8-sig").splitlines():
            if not line.startswith("F5\t"):
                continue
            _, marker, name = line.split("\t", 2)
            matches = [p for p in project.glob("*.xlp")
                       if json.loads(p.read_bytes()).get("ide", {}).get("name") == name]
            if len(matches) != 1:
                raise ValueError(f"Expected one project for {name} in {project}")
            runs.append(replay(runtime, project, matches[0], marker, base / f"run-{len(runs)}", env))
        if not runs and mode not in {"properties", "codegen", "asset-rebase",
                                      "canvas-clipboard", "copy-editor", "tab-icon-crop"}:
            raise ValueError(f"No F5 evidence in {log}")
        if sources(project) != saved:
            raise ValueError(f"Replaying {mode} modified the source project")
        report["cases"][mode] = {"binary": digest(command[0]), "log": digest(log),
                                 "sources": saved, "runs": runs}
        (out / "results.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    if args.mapping:
        write_coverage(args.mapping, out / "properties/properties.tsv", out / "all-controls",
                       {mode: compiled_forms(out / mode) for mode in modes}, out / "coverage.tsv")


if __name__ == "__main__":
    main()
