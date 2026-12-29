"""Exercise summary validation on one or more real reports, changing only temporary copies."""
import argparse
import json
from pathlib import Path
import runpy
import tempfile

module = runpy.run_path(str(Path(__file__).with_name("summarize.py")))
summarize = module["summarize"]


def check(paths, full=False):
    initial = [path.read_bytes() for path in paths]
    result = summarize(paths, network=not full)
    if result["networkSteps"] != 33 or result["networkProjects"] != 16:
        raise AssertionError("Unexpected network coverage")
    if full and (result["verifiedSteps"] != 115 + int(result["android"]["rebuilt"]) or result["verifiedProjects"] != 23):
        raise AssertionError("Unexpected full coverage")

    def invalid(files, message):
        try:
            summarize(files, network=not full)
        except ValueError as error:
            if message in str(error):
                return
            raise
        raise AssertionError("Accepted an invalid record: " + message)

    invalid(paths + [paths[0]], "duplicate or unexpected")
    positions = {name: i for i, raw in enumerate(initial) for name in json.loads(raw)["selected"]}
    with tempfile.TemporaryDirectory(prefix="showcase-summary-") as directory:
        scratch = Path(directory) / "copy.json"

        def reject(message, edit, name="journal"):
            index = positions[name]
            record = json.loads(initial[index])
            edit(record)
            scratch.write_text(json.dumps(record), encoding="utf8")
            invalid(paths[:index] + [scratch] + paths[index+1:], message)

        reject("different SDK", lambda r: r["sdk"].update({"xl.exe": "changed"}))
        reject("different verification script", lambda r: r.update(runnerStable=False))
        reject("failed or incomplete", lambda r: r.update(passed=False))
        reject("project list mismatch", lambda r: r["selected"].pop())
        reject("inputs changed", lambda r: r["projects"]["journal"]["inputs"].clear())
        reject("step did not pass", lambda r: r["projects"]["journal"]["steps"][0].update(exit=1))
        reject("missing or duplicate steps", lambda r: r["projects"]["journal"]["steps"].pop())
        reject("step did not pass", lambda r: r["projects"]["outbox"]["steps"][0].update(seconds=float("nan")), "outbox")
        for name in ("finishline", "stockroom", "maildrop", "toolcrib", "nightlog"):
            reject("missing service checks", lambda r: r["projects"][name]["steps"][1]["markers"].pop(), name)
        if full:
            reject("stale statistics", lambda r: r["projects"]["xlens"]["stats"]["maildrop"].update(lines=0), "xlens")
        if len(json.loads(initial[positions["journal"]])["selected"]) > 1:
            reject("Missing projects", lambda r: r["projects"].pop(r["selected"].pop()))
        else:
            invalid([p for i, p in enumerate(paths) if i != positions["journal"]], "Missing projects")

    if [path.read_bytes() for path in paths] != initial:
        raise AssertionError("Original changed")
    print("summary checks OK")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--full", action="store_true", help="Check all applications instead of only network services")
    parser.add_argument("reports", type=Path, nargs="+")
    arguments = parser.parse_args()
    check(arguments.reports, arguments.full)
