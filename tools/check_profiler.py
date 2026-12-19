"""End-to-end checks against the installed compiler, including its embedded TCC VFS."""
import argparse
import csv
import ctypes as ct
import io
import json
import os
import shutil
from pathlib import Path
import subprocess
import tempfile
import time

ROOT = Path(__file__).resolve().parents[1]
WIN = os.name == "nt"
EXE = ROOT / ("release/win_x64/xl.exe" if WIN else "release/linux_x64/xl")
FRAMES = ROOT / "test/profile/frames.xl"
GROUP = FRAMES.with_suffix(".xlprofile.json")
TASKS = ROOT / "test/debug/tasks.xl"


def run(*args, rc=0):
    r = subprocess.run([EXE, "profile", *args], capture_output=True, timeout=120)
    out = r.stdout.decode("utf8", "replace")
    if (rc is None and not r.returncode) or (rc is not None and r.returncode != rc):
        raise AssertionError((args, r.returncode, out[:900], r.stderr.decode("utf8", "replace")[:1400]))
    return out


def summary(file, *args):
    return json.loads(run("report", file, "--format", "json", *args))


def by_name(data):
    return {s["name"]: s for s in data["functions"]}


def record(folder, name, source, *args):
    report = folder / (name + ".xlprof")
    run(source, "--out", report, *args)
    data = summary(report)
    assert data["complete"] and not data["unavailable"], data
    return report, data


def events(report):
    return [json.loads(s) for s in report.read_text(encoding="utf8").splitlines() if s.startswith('["e",')]


def clock(folder):
    gcc = shutil.which("gcc")
    if not gcc:
        print("No host GCC, skipping the deterministic C clock fixture")
        return
    headers = folder / "__xl_runtime"
    headers.mkdir()
    for path in (ROOT / "src/runtime").glob("xl6_profile_*.h"):
        shutil.copyfile(path, headers / path.name)
    exe = folder / "clock.exe"
    subprocess.run([gcc, "-std=c11", "-D_GNU_SOURCE", "-I", folder, ROOT/"test/profile/clock.c",
                    "-o", exe, *([] if WIN else ["-pthread"])], check=True, timeout=90)
    subprocess.run([exe], cwd=folder, check=True, timeout=30)
    report = folder / "clock.xlprof"
    d = summary(report)
    f = by_name(d)
    assert d["elapsedNs"] == d["totalSelf"] == 120, d
    assert f["outer"]["self"] == 40 and f["outer"]["cuts"] == 1 and f["outer"]["calls"] == 0
    rec = f["recursive"]
    assert rec["self"] == rec["total"] == 60 and rec["sum"] == 90 and rec["mean"] == 45
    assert rec["min"] == 30 and rec["max"] == 60 and rec["calls"] == 2
    assert f["exception"]["errors"] == 1 and f["exception"]["self"] == 20
    assert sum(e[7] for e in events(report)) == 120
    print("Deterministic clock, recursion, error and two clipped edges passed", flush=True)


def timing(folder, quick):
    whole, data = record(folder, "all", FRAMES)
    f = by_name(data)
    assert f["tick"]["calls"] == 6 and f["tick"]["max"] >= 20000000
    assert f["fib"]["calls"] == 150 and f["fib"]["sum"] >= f["fib"]["total"] == f["fib"]["self"]
    assert f["fib"]["p50"] <= f["fib"]["p95"] <= f["fib"]["p99"] <= f["fib"]["max"]
    assert f["tick"]["p95"] is None and data["totalSelf"] == f["<top-level>"]["total"]
    assert f["Layout.size"]["calls"] == f["Texture.size"]["calls"] == 6
    assert str(ROOT) not in whole.read_text(encoding="utf8")
    selected, data = record(folder, "only", FRAMES, "--jit", "--include", "symbol:Layout.*")
    assert data["jit"] == 1 and list(by_name(data)) == ["Layout.size"]
    assert "Texture.size" not in selected.read_text(encoding="utf8")
    if not quick:
        assert "1 selected" in run(FRAMES, "--include", "site:frames.xl:2:Layout.size", "--preview")
        assert "Layout.size" not in run(FRAMES, "--include", "file:frames.xl", "--exclude", "Layout.*", "--preview")
        for args in (["--include", "unknown"], ["--method", "other"], ["--frame", "tick"],
                     ["--interval", "0"], ["--scope", "bad"]):
            run(FRAMES, *args, rc=None)
        run(FRAMES, "--out", whole, rc=None)
        run("report", whole, "--format", "perfetto", rc=None)
        _, caught = record(folder, "caught", ROOT/"test/debug/caught.xl")
        assert by_name(caught)["failed"]["errors"] == 1
    print("AOT, JIT, recursive accounting and class selectors passed", flush=True)
    return whole


def trace(folder, quick):
    report, data = record(folder, "frames", FRAMES, "--preset", GROUP, "--range", "布局=symbol:Layout.size")
    f = by_name(data)
    assert f["Layout.size"]["range"] == "布局"
    assert data["frames"] == 6 and data["events"] >= 168 and not data["dropped"]
    assert "<top-level>" not in f and f["tick"]["total"] == data["totalSelf"]
    intervals = events(report)
    assert len([e for e in intervals if e[4] == f["tick"]["id"] and e[6] >= 20000000]) >= 1
    assert all(e[7] <= e[6] and e[3] < e[2] for e in intervals)
    for fmt in ("perfetto", "speedscope", "html", "csv"):
        path = folder / ("offline." + fmt)
        run("report", report, "--format", fmt, "--out", path)
        s = path.read_text(encoding="utf8")
        if fmt == "csv":
            assert any(row["function"] == "tick" for row in csv.DictReader(io.StringIO(s)))
        elif fmt == "html":
            assert "tick" in s and "<script" in s and "timeline" in s
        elif fmt == "perfetto":
            intervals = json.loads(s)["traceEvents"]
            assert len(intervals) == data["events"]
            assert sum(e["name"] == "布局" for e in intervals) == 6
        else:
            profile = json.loads(s)["profiles"][0]
            assert sum(profile["weights"]) == data["totalSelf"] and len(profile["samples"]) == len(profile["weights"])
    for per in ("frame", "call"):
        diff = json.loads(run("diff", report, report, "--per", per, "--format", "json", "--fail-percent", "0"))
        assert all(not item["delta"] for item in diff["functions"])
    if not quick:
        changed = folder / "edited.xlprof"
        lines = [json.loads(s) for s in report.read_text(encoding="utf8").splitlines()]
        for item in lines[1:]:
            if item[0] == "p":
                item[7] *= 2
            elif item[0] == "s":
                item[4] += 2
        changed.write_text("".join(json.dumps(a, separators=(",", ":")) + "\n" for a in lines), encoding="utf8")
        run("diff", report, changed, "--fail-percent", "10", rc=3)
        bad = folder / "incomplete.xlprof"
        bad.write_bytes(report.read_bytes().split(b'["thread"')[0] + b'["unfinished')
        assert not summary(bad)["complete"]
        bad.write_text('{"format":"xlprof","version":1,"method":"trace"}\n["p",0]\n')
        run("report", bad, rc=None)
        _, lost = record(folder, "lost", FRAMES, "--method", "trace", "--max-events", "3")
        assert lost["events"] == 3 and lost["dropped"] and by_name(lost)["fib"]["calls"] == 150
    jobs, d = record(folder, "tasks", TASKS, "--method", "trace", "--jit")
    parts = events(jobs)
    assert d["threads"] > 1 and any(t[8] and t[9] and t[10] == 1 for t in parts)
    assert sum(t[10] == 2 and t[11] == 2 for t in parts) == 4
    if not quick:
        _, scoped = record(folder, "async", TASKS, "--method", "trace", "--scope", "subtree", "--follow-tasks", "--include", "twice")
        assert "add" in by_name(scoped) and "stream" not in by_name(scoped)
        assert not any(s["name"] == "add" for s in summary(jobs, "--thread", "1")["functions"])
    print("Frame spike, grouped paths, exports, diff, async and generator passed", flush=True)


def project(folder):
    src = folder / "工程 A"
    src.mkdir()
    out = src / "bin"
    out.mkdir()
    product = out / "product.exe"
    product.write_bytes(b"original")
    (src / "include").mkdir()
    (src / "include/constant.h").write_text("#define VALUE 77\n")
    xl = 'extern "read_value" func readValue() as c_int\n#ifdef TEST_PROFILE\nprintln(readValue())\n#end\n'
    (src / "main.xl").write_text(xl)
    c = '#include <constant.h>\nint read_value(void){return VALUE;}\n'
    if WIN:
        c = '#include <windows.h>\n' + c.replace("return VALUE;", "RECT r;return SystemParametersInfoW(SPI_GETWORKAREA,0,&r,0)?VALUE:-1;")
    (src / "main.c").write_text(c)
    good = dict(id="mix", output="bin/product.exe", includePaths=["include"], linkLibraries=["user32"] if WIN else [])
    manifest = src / "app.xlp"
    manifest.write_text(json.dumps(dict(format="xlang-project-1", kind="exe", entry="main.xl",
        ide=dict(activeConfiguration="mix", configurations=[good]))))
    report = folder / "mixed.xlprof"
    assert "77" in run(manifest, "--configuration", "mix", "-DTEST_PROFILE", "--out", report)
    assert by_name(summary(report))["read_value"]["calls"] == 1
    assert product.read_bytes() == b"original" and not list(out.glob(".xlprof-*"))
    print("Mixed C, macros, project links and output preservation passed", flush=True)


def sample(folder, quick):
    path = folder / "cpu.xl"
    n = 2500000 if quick else 18000000
    path.write_text(f"""func busy(int n) as int
    int i = 0
    int a = 1
    while i < n
        a = (a*43+7)%123457
        i += 1
    end
    return a
end
func nap()
    time.sleep(120)
end
nap()
println(busy({n}))
""")
    for mode in ([], ["--jit"]):
        _, d = record(folder, "sample" + str(len(mode)), path, "--method", "sample", "--interval", "3ms", *mode)
        assert d["method"] == "sample" and d["sampleHz"] > 0 and d["totalSelf"] > 0, d
        f = by_name(d)
        assert f["busy"]["self"] > .65 * d["totalSelf"], d
        assert all("calls" not in v and "p95" not in v for v in f.values())
        print("CPU", "JIT" if mode else "AOT", round(d["sampleHz"], 1), "Hz", f["busy"]["samples"],
              "busy samples, unknown", round(d["unknown"] / (d["totalSelf"] + d["unknown"]), 4), flush=True)
    if quick:
        return
    _, w = record(folder, "limited", path, "--duration", "35ms", "--delay", "5ms")
    assert 0 < w["elapsedNs"] <= 35000000 and by_name(w)["nap"]["cuts"] and not by_name(w)["nap"]["calls"]
    path.write_text("time.sleep(1200)\nprintln(77)\n")
    r = folder / "manual.xlprof"
    with subprocess.Popen([EXE, "profile", path, "--manual", "--out", r], stdout=subprocess.PIPE) as proc:
        for _ in range(500):
            if r.exists() and r.stat().st_size > 32:
                break
            time.sleep(.01)
        run("start", r)
        time.sleep(.12)
        run("stop", r)
        for _ in range(100):
            if b'["end",' in r.read_bytes():
                break
            time.sleep(.005)
        assert proc.poll() is None and summary(r)["complete"]
        assert proc.communicate(timeout=10)[0].strip() == b"77" and proc.returncode == 0
        assert not Path(str(r)+".control").exists()
    run("stop", r, rc=None)
    print("Delayed start, clipped calls, manual start/stop and continued execution passed", flush=True)


def modules(folder):
    lib = ct.CDLL(str(EXE.with_name("xlc.dll" if WIN else "libxlc.so")))
    p, t, n = ct.c_void_p, ct.c_char_p, ct.c_int

    def bind(name, result, *args):
        fn = getattr(lib, name)
        fn.restype, fn.argtypes = result, args
        return fn

    set_profile = bind("xlcSetProfile", n, p, t)
    for i in range(2):
        context = bind("xlcCreateContext", p, p)(None)
        assert context
        try:
            assert bind("xlcAddSourceString", n, p, t, t)(context, b"host.xl", b"func work(int n) as int\n return n+1\nend\nprintln(work(2))\n")
            report = folder / f"module{i}.xlprof"
            assert not set_profile(context, b'{"method":"timing"}')
            assert set_profile(context, json.dumps(dict(out=str(report), method="trace")).encode())
            assert not bind("xlcSetDebugMode", n, p, n)(context, 1)
            runtime = bind("xlcRuntimeContext", p, p)(context)
            mod = bind("xlcRelocateModule", p, p)(context)
            assert mod, bind("xlcGetLastError", t, p)(context)
            try:
                assert bind("xlRunModuleMain", n, p, p, p)(runtime, mod, None)
            finally:
                bind("xlDestroyModule", None, p)(mod)
            assert set_profile(context, None)
            plain = folder / f"ordinary{i}.c"
            assert bind("xlcEmitC", n, p, t)(context, str(plain).encode())
            assert b"xpr_" not in plain.read_bytes() and b"xl6_profile" not in plain.read_bytes()
        finally:
            bind("xlcDestroyContext", None, p)(context)
        assert by_name(summary(report))["work"]["calls"] == 1
    print("Per-context relocation, retirement and uninstrumented emission passed", flush=True)


def main():
    global EXE
    parser = argparse.ArgumentParser()
    parser.add_argument("--xl", type=Path, default=EXE)
    parser.add_argument("--quick", action="store_true", help="Smaller load for emulation")
    parser.add_argument("--only", choices=["clock", "timing", "trace", "sample", "project", "modules"])
    args = parser.parse_args()
    EXE = args.xl.resolve()
    (ROOT / "build").mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=ROOT / "build", prefix="profile 测试 ") as name:
        folder = Path(name)
        for case in (clock, timing, project, sample, modules, trace):
            if not args.only or args.only == case.__name__:
                if case in (modules, project, clock):
                    case(folder)
                else:
                    case(folder, args.quick)
        assert not list(folder.glob("*.xlprof.control"))
    print("Profiler checks passed")


if __name__ == "__main__":
    main()
