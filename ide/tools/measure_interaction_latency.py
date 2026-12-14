"""Run the Windows workbench input-to-frame probe against a GUI candidate."""
import argparse
import hashlib
import json
import math
import os
from pathlib import Path
import shutil
import statistics
import subprocess


IDE = Path(__file__).resolve().parents[1]
PROBE = IDE / "tests/interaction_latency_probe.c"
SYNTAX_PROBE = IDE / "tests/syntax_latency_probe.c"
RUNTIME = IDE.parent / "release/win_x64"


def sha(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def build_probe(manifest, output, source=PROBE):
    build = json.loads(manifest.read_text(encoding="utf-8-sig"))
    library = build["runtimeLibrary"]
    for path, expected in ((RUNTIME / library["runtimeBasename"], library["sdkDllSha256"]),
                           (RUNTIME / "xlangs.exe", build["languageServerSha256"]),
                           (library["importLibrary"], library["importSha256"]),
                           *build["inputs"].items()):
        if sha(path) != expected:
            raise ValueError(f"Build input changed: {path}")
    exe = output / (source.stem + ".exe")
    args = [*build["flags"], source, *build["objects"], *build["libraries"], "-o", exe]
    response = output / "probe.rsp"
    response.write_text("\n".join('"' + str(arg).replace("\\", "/") + '"' for arg in args), encoding="utf-8")
    subprocess.run([build["compiler"], "@" + str(response)], check=True)
    return exe


def fixtures(directory):
    sources = {
        "xl": ("func measure_{i}(v as int) as int\n    if v > 12\n"
               "        return v * 2 + {i}\n    end\n    return v - 1\nend\n"),
        "c": ("int measure_{i}(int v) {{\n    if (v > 12) {{\n"
              "        return v * 2 + {i};\n    }}\n    return v - 1;\n}}\n"),
    }
    for extension, template in sources.items():
        body = "".join(template.format(i=i) for i in range(5000)) + "// 中文 input "
        (directory / ("large." + extension)).write_bytes(body.encode("utf-8"))

    nodes = []
    kinds = {"text": 1, "visible": 3, "enabled": 3, "textColor": 4}
    for i in range(-1, 240):
        root = i == -1
        values = dict(x=0 if root else 4 + i % 16 * 50, y=0 if root else 4 + i // 16 * 30,
                      width=800 if root else 40, height=480 if root else 24,
                      text="Dense" if root else str(i), fontSize=14, textColor=590497535, visible=1, enabled=1)
        props = [dict(id=k, kind=kinds.get(k, 2), value=v) for k, v in values.items()]
        nodes.append(dict(id=i+2, parent=0 if root else 1, type="xui.form" if root else "xui.button",
                          name="Dense" if root else f"button{i}", slot="content", properties=props, bindings=[]))
    form = dict(format="xui.uidesign.component", version=1, nodes=nodes)
    (directory / "form.xform.json").write_text(json.dumps(form, separators=(",", ":")), encoding="utf-8")


def summarize(log, form):
    samples = {}
    for line in log.read_text().splitlines():
        phase, _, dispatch, frame, total = line.split()
        samples.setdefault(phase, []).append((float(dispatch), float(frame), float(total)))
    phases = ("select", "release", "drag") if form else ("type", "delete", "wheel")
    if any(len(samples[phase]) != 32 for phase in phases):
        raise ValueError(f"Incomplete probe output in {log}")
    result = {}
    for key, rows in samples.items():
        dispatch, frame, total = zip(*rows)
        result[key] = dict(n=len(rows), dispatchMedian=statistics.median(dispatch),
                           frameMedian=statistics.median(frame), median=statistics.median(total),
                           p95=sorted(total)[math.ceil(.95 * len(rows))-1], maximum=max(total))
    return result


def syntax_timings(exe, out, report):
    for suffix, language in (("xl", "xlang"), ("c", "c")):
        fixture = out / ("large." + suffix)
        log = out / (language + "-syntax.txt")
        env = dict(os.environ, PATH=str(RUNTIME) + os.pathsep + os.environ["PATH"],
                   TMP=str(out), TEMP=str(out))
        with log.open("wb") as stdout:
            subprocess.run([exe, fixture, language], cwd=RUNTIME, env=env, stdout=stdout,
                           check=True, timeout=150, creationflags=subprocess.CREATE_NO_WINDOW)
        samples = {"type": [], "delete": []}
        header, *lines = log.read_text().splitlines()
        trials, steps = map(int, header.split())
        if trials < 1 or steps < 1:
            raise ValueError(f"Invalid syntax timing dimensions in {log}")
        for line in lines:
            phase, trial, step, elapsed = line.split()
            if (int(trial), int(step)) != divmod(len(samples[phase]), steps):
                raise ValueError(f"Out-of-order syntax timings in {log}")
            samples[phase].append(float(elapsed))
        phases = {}
        for phase, times in samples.items():
            n = len(times)
            if n != trials * steps:
                raise ValueError(f"Incomplete syntax timings in {log}")
            stats = dict(n=n, median=statistics.median(times),
                         p95=sorted(times)[math.ceil(.95 * n)-1], maximum=max(times))
            phases[phase] = stats
            print(f"{language} syntax {phase}: median {stats['median']:.3f} ms, p95 {stats['p95']:.3f} ms")
        report["cases"][fixture.name] = dict(fixtureSha256=sha(fixture), logSha256=sha(log), phases=phases)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("manifest", type=Path, help="gui-candidate-build-inputs.json")
    parser.add_argument("output", type=Path, help="new folder for this run")
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--syntax-only", action="store_true", help="time syntax refresh during consecutive edits")
    mode.add_argument("--queued-input", action="store_true", help="post input through the native XGE queue")
    mode.add_argument("--continuous", action="store_true", help="32 queued inserts then 32 deletes, plus coarse and fine form drags")
    parser.add_argument("--verify-pixels", action="store_true", help="compare each workbench frame to a full redraw, invalidates timing results")
    args = parser.parse_args()
    if args.verify_pixels and args.syntax_only:
        parser.error("pixel verification requires workbench frames")
    out = args.output.resolve()
    out.mkdir(parents=True)
    source = SYNTAX_PROBE if args.syntax_only else PROBE
    exe = build_probe(args.manifest, out, source)
    fixtures(out)
    report = dict(buildSha256=sha(args.manifest), probeSha256=sha(source), unit="ms", cases={})
    if args.syntax_only:
        syntax_timings(exe, out, report)
        (out / "summary.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
        return
    shutil.copytree(RUNTIME / "data", out / "data")
    cases = ["mid-large.xl", "mid-large.c", "tabs-large.xl"]
    if args.continuous:
        cases.extend(["form.xform.json", "fine-form.xform.json"])
    elif not args.queued_input:
        cases.extend(["form.xform.json", "large.xl", "large.c"])
    cases.append("mid-auto-large.xl")
    report["input"] = ("XGE continuous, XUI form" if args.continuous else
                       "XGE queue" if args.queued_input else "XUI")
    report["verifyPixels"] = args.verify_pixels
    for case in cases:
        directory = out / (case + "-run")
        directory.mkdir()
        fixture = out / case.removeprefix("mid-").removeprefix("tabs-").removeprefix("auto-").removeprefix("fine-")
        command = [exe, fixture, directory / "settings.json", directory / "diagnostics"]
        if case.startswith(("mid-", "tabs-")):
            mode = "tabs" if case.startswith("tabs-") else "middle"
            prefix = "queued-continuous-" if args.continuous else "queued-" if args.queued_input else ""
            command.append(prefix + mode)
        elif case.startswith("fine-"):
            command.append("fine")
        if case.startswith("mid-auto-"):
            # The workbench resolves its server next to the host executable.
            shutil.copy2(RUNTIME / "xlangs.exe", out / "xlangs.exe")
            command.append(RUNTIME / "xl.exe")
        log = directory / "times.txt"
        env = dict(os.environ, PATH=str(RUNTIME) + os.pathsep + os.environ["PATH"],
                   TMP=str(directory), TEMP=str(directory))
        if args.verify_pixels:
            env["XIDE_PROBE_PIXELS"] = "1"
        else:
            env.pop("XIDE_PROBE_PIXELS", None)
        with log.open("wb") as stdout, (directory / "stderr.txt").open("wb") as stderr:
            subprocess.run(command, cwd=RUNTIME, env=env, stdout=stdout, stderr=stderr, check=True,
                           timeout=150, creationflags=subprocess.CREATE_NO_WINDOW)
        stats = summarize(log, case.endswith(".json"))
        report["cases"][case] = dict(fixtureSha256=sha(fixture), logSha256=sha(log))
        if args.verify_pixels:
            print(f"{case}: all sampled frames match full redraw", flush=True)
            continue
        report["cases"][case]["phases"] = stats
        for name, phase in stats.items():
            if phase["n"] == 32:
                print(f"{case} {name}: median {phase['median']:.2f} ms, p95 {phase['p95']:.2f} ms", flush=True)
    (out / "summary.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
