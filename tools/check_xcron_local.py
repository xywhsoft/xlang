"""Check local crontab compatibility offline in separate JIT and standalone processes."""

import argparse
import json
import os
from pathlib import Path
import subprocess
import sys

from check_xcron import PACKAGE
from check_xjwt import run, sha256


def check(xl, out, legacy=None, *, zones=False, timeout=180):
    out.mkdir(parents=True, exist_ok=False)
    current = PACKAGE
    roots = {"xcron": current}
    if legacy:
        if legacy.name != "crontab" or not (legacy / "xlang.package.json").is_file():
            raise ValueError("--legacy requires a crontab package directory")
        roots["crontab"] = legacy
    env = dict(os.environ)
    env.pop("XLANG_PACKAGE_PATH", None)
    samples = {"local_transcript": [None], "local_contract": [None]}
    if zones:
        if not sys.platform.startswith("linux"):
            raise ValueError("--zones requires Linux and the IANA time zone database")
        samples["local_timezone"] = ["UTC", "America/New_York", "Australia/Lord_Howe"]
    expected = {}
    reports = {}
    for name, package in roots.items():
        work = out / name
        work.mkdir()
        build_env = dict(env, XLANG_PACKAGE_PATH=str(package.parent))
        reports[name] = {}
        for test, locations in samples.items():
            source = current / "test" / (test + ".xl")
            if package != current:
                code = source.read_text(encoding="utf8")
                if not code.startswith("import xcron\n"):
                    raise ValueError("the legacy fixture must replace exactly one xcron import")
                source = work / source.name
                source.write_text(code.replace("import xcron\n", "import crontab as xcron\n", 1), encoding="utf8")
            image = work / (test + (".exe" if os.name == "nt" else ""))
            report = work / (test + "-inputs.json")
            run([xl, "build", source, "--input-report", report, "-o", image], work, build_env, timeout=timeout)
            inputs = json.loads(report.read_bytes())
            paths = {Path(item["path"]).resolve() for item in inputs["files"]}
            manifest = package / "xlang.package.json"
            if not inputs["complete"] or manifest.resolve() not in paths:
                raise ValueError(f"did not build with {manifest}")
            result = reports[name][test] = dict(image=sha256(image), source=sha256(source),
                                                 inputs=sha256(report), outputs={})
            for zone in locations:
                args = [zone] if zone else []
                active = dict(env, TZ=zone) if zone else env
                compiler_env = dict(build_env, TZ=zone) if zone else build_env
                jit = run([xl, "run", source, *(["--", *args] if args else [])], work,
                          compiler_env, timeout=timeout)
                aot = run([image, *args], work, active, timeout=timeout)
                if not aot or aot != jit or expected.setdefault((test, zone), aot) != aot:
                    raise ValueError(f"inconsistent {name} {test} output for {zone}")
                if test == "local_transcript" and len(aot.splitlines()) != 38:
                    raise ValueError("incomplete local crontab comparison")
                tag = (zone or "system").replace("/", "-")
                log = work / (test + "-" + tag + ".txt")
                log.write_text(aot + "\n", encoding="utf8")
                result["outputs"][tag] = sha256(log)
                print(name, test, tag, "JIT and standalone passed", flush=True)
    summary = dict(compiler=sha256(xl), packages=reports)
    (out / "report.json").write_text(json.dumps(summary, indent=2) + "\n", encoding="utf8")
    return summary


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", required=True, type=Path)
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("--legacy", type=Path, help="compare against an existing crontab package")
    parser.add_argument("--zones", action="store_true", help="exercise Linux DST, half-hour and historical offsets")
    args = parser.parse_args()
    try:
        check(args.xl.resolve(), args.out.resolve(), args.legacy.resolve() if args.legacy else None, zones=args.zones)
    except (ValueError, KeyError, RuntimeError, OSError, subprocess.TimeoutExpired) as exc:
        parser.exit(1, f"local cron verification failed: {exc}\n")
