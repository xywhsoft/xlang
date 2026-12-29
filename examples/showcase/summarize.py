"""Check a complete set of showcase verification records against the current checkout."""
import argparse
import hashlib
import json
import math
import os
from pathlib import Path
import runpy

HERE = Path(__file__).resolve().parent
VERIFY = HERE / "verify.py"
runner = runpy.run_path(str(VERIFY))
NAMES = runner["NAMES"]
NETWORK = runner["NETWORK"]
digest = runner["digest"]


def identity():
    return digest(VERIFY), {name: digest(runner["SDK"] / name) for name in ("xl.exe", "xlc.dll", "xlangs.exe")}


def validate_project(name, project):
    if project.get("passed") is not True or project.get("error"):
        raise ValueError(f"{name}: verification failed or unfinished")
    steps = project["steps"]
    expected = {"journal": 3, "assistant": 1, "office": 1, "tidepost": 1, "circuit": 1,
                "ledger": 6, "xlens": len(NAMES)*3+2}.get(name, 2)
    titles = [step["step"] for step in steps]
    if name == "ledger" and "Build ARM64 APK" not in titles:
        expected -= 1  # --apk verifies an existing package
    if len(steps) != expected or len(set(titles)) != expected:
        raise ValueError(f"{name}: missing or duplicate steps")
    if any(step["exit"] != 0 or step["missing"] or not math.isfinite(step["seconds"])
           or step["seconds"] < 0 for step in steps):
        raise ValueError(f"{name}: step did not pass")
    # The service runner explicitly requires live traffic and a second process after restart.
    if name in ("callboard", "parcel", "greenhouse", "stockroom", "finishline", "outbox", "maildrop", "toolcrib", "nightlog"):
        markers = [name + " network OK", name + " restart OK"]
        if name in ("callboard", "parcel", "finishline", "nightlog"):
            markers.append(name + " browser OK")
        if steps[0]["markers"] != [name + " model OK"] or steps[1]["markers"] != markers:
            raise ValueError(f"{name}: missing service checks")
    current = runner["snapshot"](name)
    if current != project["inputs"]:
        raise ValueError(f"{name}: inputs changed")
    canonical = json.dumps(current, ensure_ascii=False, sort_keys=True, separators=(",", ":"))
    return {"inputHash": hashlib.sha256(canonical.encode()).hexdigest(),
            "stepSeconds": {step["step"]: step["seconds"] for step in steps}}


def source_counts(name):
    """A separately run xlens must describe the sources being summarized now."""
    counts = {"xlang": 0, "c": 0, "lines": 0, "nonblank": 0}
    for source in (HERE / name).rglob("*"):
        if source.suffix not in (".xl", ".c") or not source.is_file():
            continue
        lines = source.read_text(encoding="utf-8-sig").split("\n")
        if not lines[-1]:
            lines.pop()
        counts["c" if source.suffix == ".c" else "xlang"] += 1
        counts["lines"] += len(lines)
        counts["nonblank"] += sum(bool(line.strip()) for line in lines)
    return counts


def summarize(paths, network=False):
    script, sdk = identity()
    expected = NETWORK if network else NAMES
    projects = {}
    reports = []
    details = {}
    for path in paths:
        raw = path.read_bytes()
        record = json.loads(raw)
        if record.get("platform") != "Windows x64" or record.get("passed") is not True:
            raise ValueError(f"{path.name}: failed or incomplete run")
        if record["runner"] != script or record["runnerStable"] is not True:
            raise ValueError(f"{path.name}: different verification script")
        if record["sdk"] != sdk or record["sdkStable"] is not True:
            raise ValueError(f"{path.name}: different SDK")
        selected = record["selected"]
        if not selected or selected != list(record["projects"]):
            raise ValueError(f"{path.name}: project list mismatch")
        reports.append({"file": path.name, "sha256": hashlib.sha256(raw).hexdigest(), "projects": selected})
        for name, result in record["projects"].items():
            if name not in expected or name in projects:
                raise ValueError(f"{name}: duplicate or unexpected project")
            projects[name] = validate_project(name, result)
            if name == "ledger":
                details["android"] = {"apkSha256": result["apk"]["sha256"],
                                      "rebuilt": "Build ARM64 APK" in projects[name]["stepSeconds"],
                                      "deviceTested": record["androidDeviceTested"]}
            elif name == "circuit":
                demo = Path(os.environ.get("CIRCUIT_DEMO2", "D:/game_git/数字电路模拟器/demo2")) / "game"
                reference = json.loads((HERE / name / "tested-inputs.json").read_text(encoding="utf-8"))
                if not result["sameDemo2Inputs"] or result["demo2"] != reference:
                    raise ValueError("circuit: unexpected demo2 inputs")
                if any(digest(demo / key) != value for key, value in reference.items()):
                    raise ValueError("circuit: demo2 changed")
                details["demo2Files"] = len(reference)
            elif name == "xlens":
                if list(result["stats"]) != list(NAMES):
                    raise ValueError("xlens: incomplete statistics")
                for application, counts in result["stats"].items():
                    if counts != source_counts(application):
                        raise ValueError(f"xlens: stale statistics for {application}")
                details["sourceCounts"] = result["stats"]
    missing = [name for name in expected if name not in projects]
    if missing:
        raise ValueError("Missing projects: " + ", ".join(missing))
    if identity() != (script, sdk):
        raise ValueError("Verification script or SDK changed while reading reports")
    return {
        "platform": "Windows x64",
        "verifiedProjects": len(projects),
        "verifiedSteps": sum(len(v["stepSeconds"]) for v in projects.values()),
        "networkProjects": len(NETWORK),
        "networkSteps": sum(len(projects[name]["stepSeconds"]) for name in NETWORK),
        "reports": reports,
        "runnerSha256": script,
        "sdkSha256": sdk,
        "inputHash": "SHA-256 of UTF-8 verify.snapshot(name) as JSON with sorted keys, ensure_ascii=False, separators=(',',':')",
        "projects": {name: projects[name] for name in expected},
        **details
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reports", type=Path, nargs="+")
    parser.add_argument("--network", action="store_true", help="Require exactly the sixteen network services")
    parser.add_argument("--output", type=Path, help="Write a new JSON file instead of printing it")
    args = parser.parse_args()
    try:
        result = summarize(args.reports, args.network)
        text = json.dumps(result, ensure_ascii=False, indent=2)
        if args.output:
            with args.output.open("x", encoding="utf-8", newline="\n") as stream:
                stream.write(text + "\n")
            print(f'{result["verifiedProjects"]} projects, {result["verifiedSteps"]} steps: {args.output}')
        else:
            print(text)
    except (OSError, KeyError, ValueError, TypeError) as error:
        parser.error(str(error))


if __name__ == "__main__":
    main()
