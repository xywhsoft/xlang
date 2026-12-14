"""Compare two installed xlang toolchains using identical release examples and fresh CLI processes."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import statistics
import subprocess
import time


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def identity(xl):
    root = xl.parent
    files = [xl, root / ("xlc.dll" if os.name == "nt" else "libxlc.so"),
             root / ("xl.dll" if os.name == "nt" else "libxl.so"),
             root / "include/xrt.h", root / "include/xruntime.h"]
    for package in ("xhttp", "xge", "_xge_native", "xui", "xacme"):
        files.append(root / "extlibs" / package / "xlang.package.json")
    native = root / "extlibs/xhttp/native"
    if native.is_dir():
        files.extend(sorted(native.rglob("*")))
    return {p.relative_to(root).as_posix(): digest(p) for p in files if p.is_file()}


def run(command, cwd, env):
    if os.name == "nt":
        import ctypes
        from ctypes import wintypes
    else:
        import resource
        before = resource.getrusage(resource.RUSAGE_CHILDREN)
    started = time.perf_counter()
    with subprocess.Popen(command, cwd=cwd, env=env, stdout=subprocess.PIPE, stderr=subprocess.PIPE) as process:
        try:
            stdout, stderr = process.communicate(timeout=240)
        except subprocess.TimeoutExpired:
            process.kill()
            process.communicate()
            raise
        wall = time.perf_counter() - started
        if process.returncode:
            raise RuntimeError(f"{command} exited {process.returncode}\n{(stdout + stderr)[-2000:]!r}")
        if os.name == "nt":
            ticks = [ctypes.c_uint64() for _ in range(4)]
            if not ctypes.windll.kernel32.GetProcessTimes(
                    wintypes.HANDLE(int(process._handle)), *(ctypes.byref(t) for t in ticks)):
                raise ctypes.WinError()
            cpu = (ticks[2].value + ticks[3].value) / 1e7
        else:
            after = resource.getrusage(resource.RUSAGE_CHILDREN)
            cpu = after.ru_utime + after.ru_stime - before.ru_utime - before.ru_stime
    return dict(wall=round(wall, 6), cpu=round(cpu, 6), stdout=stdout.decode("utf-8", "replace").strip())


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for option in ("baseline", "candidate", "release", "out"):
        parser.add_argument("--" + option, type=Path, required=True)
    parser.add_argument("--rounds", default=4, type=int)
    parser.add_argument("--cases", nargs="+")
    parser.add_argument("--actions", nargs="+", choices=["check", "build", "run"], default=["build"])
    args = parser.parse_args()
    if args.rounds < 1:
        parser.error("at least one round is required")
    release, out = args.release.resolve(), args.out.resolve()
    compilers = dict(baseline=args.baseline.resolve(), candidate=args.candidate.resolve())
    examples = release / "examples"
    cases = {
        "hello": (out / "hello.xl", "hello"),
        "json": (examples / "stdlib/text/stdlib_json.xl", "json=ok"),
        "acme": (release / "extlibs/xacme/test/basic.xl", "xacme basic ok"),
        "http": (release / "extlibs/xhttp/examples/derive_origin_from_url.xl", "https://app.example"),
        "xge": (out / "xge.xl", ""),
        "game": (examples / "games/2048.xl", None),
        "checkbox": (examples / "xui/checkbox.xl", None),
    }
    selected = args.cases or list(cases)
    # Opt in to the different XUI import graphs without changing the standard suite.
    cases["xui_single"] = (out / "xui.xl", "xui ok")
    cases["code_editing"] = (examples / "xui/code_editing.xl", "Hello xlang")
    cases["xui_shared"] = (out / "shared.xl", "shared ok")
    if set(selected) - cases.keys():
        parser.error("unknown case, choose from " + ", ".join(cases))
    env = dict(os.environ)
    env.pop("XLANG_PACKAGE_PATH", None)
    out.mkdir(parents=True)
    (out / "hello.xl").write_text('print("hello")\n', encoding="utf-8")
    (out / "xge.xl").write_text("import xge\nprint(xge.getBuildFeatures())\n", encoding="utf-8")
    if "xui_single" in selected:
        (out / "xui.xl").write_text(
            'import xui\nassert int(xui.XUI_VERSION_MAJOR) > 0\nprintln("xui ok")\n', encoding="utf-8")
    if "xui_shared" in selected:
        imports, checks = [], []
        for n in range(4):
            name = f"view{n}"
            (out / f"{name}.xl").write_text(
                f"import xui as ui{n}\nexport func {name}() as int\n"
                f" return int(ui{n}.XUI_VERSION_MAJOR)\nend\n", encoding="utf-8")
            imports.append(f'from "./{name}.xl" import {name}')
            checks.append(f"assert {name}() > 0")
        (out / "shared.xl").write_text(
            "\n".join([*imports, *checks, 'println("shared ok")', ""]), encoding="utf-8")
    report = {"complete": False, "units": "seconds", "rounds": args.rounds,
              "compilers": {key: identity(xl) for key, xl in compilers.items()}, "cases": {}}
    summary = out / "results.json"
    for label in selected:
        source, expected = cases[label]
        sha = digest(source)
        for action in args.actions:
            if action == "run" and expected is None:
                continue  # interactive graphics example
            key = label + "-" + action
            samples = []
            item = {"input": str(source), "sha256": sha, "samples": samples}
            report["cases"][key] = item
            output = None
            for i in range(args.rounds):
                # Alternate order to distribute OS page cache and load changes.
                for name in list(compilers)[::1 if i % 2 == 0 else -1]:
                    folder = out / key / f"{i}-{name}"
                    folder.mkdir(parents=True)
                    cmd = [compilers[name], action, source]
                    exe = folder / ("sample.exe" if os.name == "nt" else "sample")
                    if action == "build":
                        cmd += ["-o", exe]
                    row = run(cmd, folder, env)
                    row.update(round=i, compiler=name)
                    if action == "build":
                        row.update(bytes=exe.stat().st_size, sha256=digest(exe))
                        if expected is not None:
                            row["stdout"] = run([exe], folder, env)["stdout"]
                    if action != "check" and expected is not None:
                        if not row["stdout"] or expected not in row["stdout"]:
                            raise ValueError(f"{key} unexpected output {row['stdout']!r}")
                        if output is not None and output != row["stdout"]:
                            raise ValueError(f"{key} differing outputs")
                        output = row["stdout"]
                    samples.append(row)
                    print(key, i, name, row["wall"], row["cpu"], flush=True)
                    summary.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
            if digest(source) != sha:
                raise ValueError(f"source changed during measurement: {source}")
            for metric in ("wall", "cpu"):
                values = {name: statistics.median(row[metric] for row in samples if row["compiler"] == name)
                          for name in compilers}
                if values["baseline"]:
                    values["reductionPercent"] = round(100 * (1 - values["candidate"] / values["baseline"]), 1)
                item[metric] = values
            summary.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    for name, xl in compilers.items():
        if identity(xl) != report["compilers"][name]:
            raise ValueError(f"{name} compiler or package changed during measurement")
    report["complete"] = True
    summary.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(summary)


if __name__ == "__main__":
    main()
