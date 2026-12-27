"""Run the Volc package imports and the public examples against a selected CLI."""

import argparse
from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
from pathlib import Path
import tempfile

import check_http_compat as suite


HERE = Path(__file__).resolve().parent
ROOT = suite.ROOT
PACKAGES = ("volc.core", "volc.phone", "volc.sts")
EXAMPLES = {
    "volc.core": {
        "01_sort_and_encode_the_canonical_query": "Action=ListApps&Limit=10&Name=tea%20blend&Version=2020-01-01",
        "02_inspect_a_signature_previews_body_digest":
            "20240102T030405Z\n8e30b9228ea2225c404836a28facf22fc09e12de42416dbd81bb88b499997df7\ntrue",
        "03_handle_an_invalid_signing_date": "false\ninvalid x_date",
    },
    "volc.phone": {
        "01_build_a_request_body_for_a_named_instance": "training-product\nworkshop-pod",
        "02_distinguish_success_and_service_error_responses": "true\nreq-a\nworkshop-pod\nfalse\nreq-b\nNotFound",
        "03_compare_running_and_finished_task_states": "running\nsuccess\nfailed",
    },
    "volc.sts": {
        "01_read_the_duration_from_an_assume_role_preview": "Action=AssumeRole\nDurationSeconds=900\n20240102T030405Z",
        "02_read_expiry_from_a_fixture_response": "2030-01-01T00:00:00Z\ntrue",
        "03_reject_a_missing_session_token": "accepted\nmissing field",
    },
}


def inputs(cli, packages):
    """Include the exact source and native dependency closure, including optional fixtures."""
    result = {"cli": suite.sha256(cli), "trees": {}}
    for dll in ("xl.dll", "xlc.dll"):
        path = cli.with_name(dll)
        if path.is_file():
            result[dll] = suite.sha256(path)
    pending = list(PACKAGES)
    allowed = set(PACKAGES) | set(suite.CASES) | {"xhttp"}
    while pending:
        name = pending.pop()
        if name in result["trees"]:
            continue
        if name not in allowed:
            raise ValueError(f"unexpected dependency {name}")
        folder = packages / name
        meta = json.loads((folder / "xlang.package.json").read_bytes())
        if meta["name"] != name:
            raise ValueError(f"package name mismatch for {name}")
        pending.extend(dep["name"] for dep in meta["dependencies"])
        paths = sorted(p.relative_to(folder).as_posix() for p in folder.rglob("*") if p.is_file())
        rows = "".join(f"{suite.sha256(folder / p)}  {p}\n" for p in paths)
        result["trees"][name] = hashlib.sha256(rows.encode()).hexdigest()
    return result


def cases():
    yield "volc.core", ROOT / "test/cases/extlib_volc_core.xl", ""
    yield "volc.core", HERE / "volc_boundaries.xl", "Volc text and preview boundaries ok\n"
    for name, items in EXAMPLES.items():
        directory = ROOT / "examples/learn/extlibs" / name.replace(".", "-")
        found = {p.stem for p in directory.glob("*.xl")}
        if found != set(items):
            raise ValueError(f"example inventory changed for {name}: {sorted(found ^ set(items))}")
        for stem, output in items.items():
            yield name, directory / (stem + ".xl"), output + "\n"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cli", type=Path, default=suite.RUNTIME / "xl.exe")
    parser.add_argument("--packages", type=Path, default=suite.RUNTIME / "extlibs")
    parser.add_argument("--jobs", type=int, choices=(1, 2, 3, 4), default=2)
    parser.add_argument("--report", type=Path)
    args = parser.parse_args()
    cli, packages = args.cli.resolve(), args.packages.resolve()
    before = inputs(cli, packages)
    tests = list(cases())
    work = ROOT / "build/test"
    work.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="volc-examples-", dir=work) as temp:
        def run(item):
            result = suite.run_case(item, cli, packages, Path(temp),
                                    validate_output=lambda text, expected: text == expected)
            print("PASS" if result["passed"] else "FAIL", result["case"], flush=True)
            if not result["passed"]:
                print(json.dumps(result["steps"], ensure_ascii=False), flush=True)
            return result

        with ThreadPoolExecutor(args.jobs) as pool:
            results = list(pool.map(run, tests))
    stable = before == inputs(cli, packages) and all(
        result["sha256"] == suite.sha256(item[1]) for item, result in zip(tests, results))
    if args.report:
        report = {"inputs": before, "inputsUnchanged": stable, "results": results}
        args.report.write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    return int(not stable or any(not r["passed"] for r in results))


if __name__ == "__main__":
    raise SystemExit(main())
