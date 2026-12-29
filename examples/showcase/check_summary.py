"""Exercise summary validation with a real successful --network report and isolated copies."""
import argparse
from copy import deepcopy
import json
from pathlib import Path
import runpy
import tempfile

module = runpy.run_path(str(Path(__file__).with_name("summarize.py")))
summarize = module["summarize"]


def expect_failure(paths, message):
    try:
        summarize(paths, network=True)
    except ValueError as error:
        if message in str(error):
            return
        raise
    raise AssertionError("Accepted an invalid record: " + message)


def check(path):
    initial = path.read_bytes()
    result = summarize([path], network=True)
    if result["verifiedSteps"] != 27 or result["verifiedProjects"] != 13:
        raise AssertionError("Unexpected coverage")
    expect_failure([path, path], "duplicate or unexpected")
    with tempfile.TemporaryDirectory(prefix="showcase-summary-") as directory:
        scratch = Path(directory) / "copy.json"
        source = json.loads(initial)

        def reject(message, edit):
            record = deepcopy(source)
            edit(record)
            scratch.write_text(json.dumps(record), encoding="utf8")
            expect_failure([scratch], message)

        reject("different SDK", lambda r: r["sdk"].update({"xl.exe": "changed"}))
        reject("different verification script", lambda r: r.update(runnerStable=False))
        reject("failed or incomplete", lambda r: r.update(passed=False))
        reject("project list mismatch", lambda r: r["selected"].pop())
        reject("inputs changed", lambda r: r["projects"]["journal"]["inputs"].clear())
        reject("step did not pass", lambda r: r["projects"]["journal"]["steps"][0].update(exit=1))
        reject("missing or duplicate steps", lambda r: r["projects"]["journal"]["steps"].pop())
        reject("step did not pass", lambda r: r["projects"]["outbox"]["steps"][0].update(seconds=float("nan")))
        reject("missing service checks", lambda r: r["projects"]["finishline"]["steps"][1]["markers"].pop())
        reject("missing service checks", lambda r: r["projects"]["stockroom"]["steps"][1]["markers"].pop())
        reject("Missing projects", lambda r: r["projects"].pop(r["selected"].pop()))
    if path.read_bytes() != initial:
        raise AssertionError("Original changed")
    print("summary checks OK")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("report", type=Path)
    check(parser.parse_args().report)
