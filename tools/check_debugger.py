"""Real stdio DAP conversations. No mock compiler, target, stack or transport."""
import argparse
import hashlib
import json
import os
from pathlib import Path
from queue import Empty, Queue
import secrets
import sys
import subprocess
import tempfile
import threading
import time

ROOT = Path(__file__).resolve().parents[1]
FIX = ROOT / "test" / "debug"
RUNTIME = ROOT / "release" / ("win_x64" if os.name == "nt" else "linux_x64")
XL = RUNTIME / ("xl.exe" if os.name == "nt" else "xl")


class Dap:
    def __init__(self):
        self.p = subprocess.Popen([XL, "dap"], cwd=RUNTIME, stdin=subprocess.PIPE,
                                  stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        self.q = Queue()
        self.seq = 0
        self.pending = []
        self.log = []
        threading.Thread(target=self.read, daemon=True).start()

    def read(self):
        try:
            out = self.p.stdout
            last = 0
            while True:
                line = out.readline()
                if not line:
                    break
                assert line.startswith(b"Content-Length: "), line
                size = int(line.split(b":")[1])
                assert out.readline() == b"\r\n"
                packet = json.loads(out.read(size))
                assert packet["seq"] > last
                last = packet["seq"]
                self.q.put(packet)
        except Exception as exc:
            self.q.put(exc)
        finally:
            self.q.put(None)

    def send(self, command, **args):
        self.seq += 1
        msg = json.dumps(dict(seq=self.seq, type="request", command=command, arguments=args),
                         ensure_ascii=False).encode()
        packet = f"Content-Length: {len(msg)}\r\n\r\n".encode() + msg
        for part in (packet[:5], packet[5:]):
            self.p.stdin.write(part)
            self.p.stdin.flush()
        return self.seq

    def wait(self, key, value, ok=True):
        deadline = time.monotonic() + 25
        while True:
            for i, message in enumerate(self.pending):
                if message.get(key) == value:
                    self.pending.pop(i)
                    assert message.get("success", True) == ok, message
                    return message.get("body", {})
            try:
                message = self.q.get(timeout=max(0, deadline-time.monotonic()))
            except Empty:
                raise AssertionError((key, value, self.p.poll(), self.log[-6:]))
            if isinstance(message, Exception):
                raise message
            assert message is not None, (key, value, self.log[-6:])
            self.log.append(message)
            self.pending.append(message)

    def req(self, command, ok=True, **args):
        return self.wait("request_seq", self.send(command, **args), ok)

    def event(self, event):
        return self.wait("event", event)

    def __enter__(self):
        caps = self.req("initialize", adapterID="xlang", linesStartAt1=True, columnsStartAt1=True)
        assert caps["supportsConfigurationDoneRequest"]
        return self

    def launch(self, program, **opts):
        self.start = self.send("launch", program=str(program), **opts)
        self.event("initialized")

    def points(self, path, *lines):
        points = self.req("setBreakpoints", source={"path": str(path)},
                          breakpoints=[dict(line=n) if isinstance(n, int) else n for n in lines])
        assert len(points["breakpoints"]) == len(lines)
        return [p["verified"] for p in points["breakpoints"]]

    def go(self):
        self.req("configurationDone")
        self.wait("request_seq", self.start)

    def stop(self, reason):
        e = self.event("stopped")
        assert e["reason"] == reason, e
        self.tid = e["threadId"]
        threads = self.req("threads")["threads"]
        assert self.tid in [t["id"] for t in threads]
        frames = self.req("stackTrace", threadId=self.tid)["stackFrames"]
        assert frames
        self.frame = frames[0]["id"]
        return frames

    def scope(self, name):
        scopes = self.req("scopes", frameId=self.frame)["scopes"]
        return next(x["variablesReference"] for x in scopes if x["name"] == name)

    def variables(self, ref):
        return {x["name"]: x["value"] for x in self.req("variables", variablesReference=ref)["variables"]}

    def resume(self, cmd="continue"):
        self.req(cmd, threadId=self.tid)

    def finish(self, code=0):
        exit_code = self.event("exited")["exitCode"]
        self.event("terminated")
        if code is not None:
            assert exit_code == code, self.log[-6:]
        return "".join(m["body"]["output"] for m in self.log if m.get("event") == "output")

    def __exit__(self, exc, *args):
        try:
            if not exc:
                self.req("disconnect")
                self.p.wait(4)
                assert self.p.returncode == 0
        finally:
            if self.p.poll() is None:
                self.p.stdin.close()
                try:
                    self.p.wait(4)
                except subprocess.TimeoutExpired:
                    self.p.kill()
            stderr = self.p.stderr.read()
            if stderr or exc:
                print("adapter", stderr[-1000:], "last messages", str(self.log[-4:])[-1800:])
            for f in (self.p.stdin, self.p.stdout, self.p.stderr):
                f.close()


def project_case(folder):
    project = folder / "native project"
    project.mkdir()
    inc, libs, out = project/"include files", project/"link files", project/"bin"
    for path in (inc, libs, out):
        path.mkdir()
    (inc/"debug_value.h").write_text("#define DEBUG_VALUE 47\n")
    (project/"main.xl").write_text('extern "read_value" func readValue() as c_int\n'
                                   'println(readValue())\nprintln(path.appDir())\n')
    # A private import name tests --lib-path separately from system --link.
    links = []
    native = '#include <debug_value.h>\n'
    if os.name == "nt":
        links = ["user32", "debug_gdi"]
        (libs/"debug_gdi.def").write_text("LIBRARY GDI32.dll\nEXPORTS\nGetStockObject\n")
        native += """#include <windows.h>
int read_value(void) {
    RECT work;
    return SystemParametersInfoW(SPI_GETWORKAREA,0,&work,0) && GetStockObject(BLACK_BRUSH) ? DEBUG_VALUE : -1;
}
"""
    else:
        native += "int read_value(void) {return DEBUG_VALUE;}\n"
    (project/"main.c").write_text(native)
    product = out/"product.exe"
    product.write_bytes(b"existing product")
    manifest = project/"demo.xlp"
    good = dict(id="native", includePaths=[inc.name], libraryPaths=[libs.name],
                linkLibraries=links, output="bin/product.exe")
    bad = dict(id="missing", output="bin/product.exe")
    manifest.write_text(json.dumps(dict(format="xlang-project-1", kind="exe", entry="main.xl",
        ide=dict(activeConfiguration=good["id"], configurations=[bad, good]))), encoding="utf-8-sig")
    for jit in (False, True):
        with Dap() as d:
            d.launch(manifest, cwd=str(folder), jit=jit)
            d.go()
            lines = d.finish().splitlines()
            assert lines[0] == "47", lines
            if not jit:
                assert Path(lines[1]) == out, lines
    with Dap() as d:
        # Session selection takes precedence. Missing headers must fail the build.
        d.req("launch", ok=False, program=str(manifest), configurationId=bad["id"])
        assert "debug_value.h" in d.finish(None)
    with Dap() as d:
        d.req("launch", ok=False, program=str(manifest), configurationId="unknown")
        d.finish(None)
    assert list(out.iterdir()) == [product] and product.read_bytes() == b"existing product"


def source_case(folder, other):
    main, helper = folder / "main.xl", folder / "helper.xl"
    with Dap() as d:
        d.launch(folder / ("demo.xlp" if other else "main.xl"), buildArgs=["-DOTHER"] if other else [])
        assert d.points(main, 5, 7, 9) == [other, not other, True]
        assert d.points(helper, 2) == [True]
        sources = d.req("loadedSources")["sources"]
        assert {Path(f["path"]) for f in sources} == {main, helper}
        for f in sources:
            assert f["checksums"][0]["checksum"] == hashlib.sha256(Path(f["path"]).read_bytes()).hexdigest()
        assert len(d.event("xlang/build")["preprocessSha256"]) == 64
        d.go()
        assert d.stop("breakpoint")[0]["line"] == (5 if other else 7)
        d.resume("next")
        assert d.stop("breakpoint")[0]["line"] == 9
        x = 7 if other else 5
        assert d.variables(d.scope("Globals"))["输入"] == str(x)
        d.resume("stepIn")
        stack = d.stop("breakpoint")
        assert [(Path(f["source"]["path"]), f["line"]) for f in stack] == [(helper, 2), (main, 9)]
        assert stack[0]["name"] == "twice"
        assert d.variables(d.scope("Arguments")) == {"v": str(x)}
        old = d.scope("Locals")
        assert d.variables(old)["result"] == "<uninitialized>"
        d.resume("next")
        assert d.stop("step")[0]["line"] == 3
        d.req("variables", ok=False, variablesReference=old)
        assert d.variables(d.scope("Locals"))["result"] == str(x*2)
        d.resume("next")
        assert d.stop("step")[0]["line"] == 4
        assert d.variables(d.scope("Locals"))["name"] == "你好"
        d.resume("stepOut")
        assert d.stop("step")[0]["line"] == 10
        d.resume()
        assert d.finish().splitlines() == [str(x*2+1), "完成😀"]


def inspect_values(folder):
    with Dap() as d:
        source = folder / "values.xl"
        d.launch(source)
        assert d.points(source, 12) == [True]
        d.go()
        d.stop("breakpoint")
        scope = d.scope("Locals")
        variables = d.req("variables", variablesReference=scope)["variables"]
        refs = {v["name"]: v["variablesReference"] for v in variables}
        assert d.variables(refs["item"]) == {"n": "10", "text": "old"}, variables
        assert d.req("variables", variablesReference=refs["values"], start=1, count=1)["variables"][0]["value"] == "2"
        for expr, expected in [
                ("values[1] + item.n * 2", "22"), ("k > 1 && x == 3", "true"),
                ("x == 3 || 1/0", "true"), ('item.text == "old"', "true")]:
            result = d.req("evaluate", frameId=d.frame, expression=expr)
            assert result["result"] == expected, result
        for expr in ("show(3)", "k = 0", "1/0", "9223372036854775807+1", "values[-1]"):
            d.req("evaluate", ok=False, frameId=d.frame, expression=expr)
        d.req("setVariable", ok=False, variablesReference=scope, name="k", value="2.5")
        assert d.req("setVariable", variablesReference=scope, name="k", value="k+2")["value"] == "7"
        d.req("setVariable", variablesReference=scope, name="label", value='"新值"')
        assert d.variables(scope)["label"] == "新值"
        d.resume()
        assert d.finish().splitlines() == ["新值", "19"]


def task_cases(folder):
    source = folder / "tasks.xl"
    with Dap() as d:
        d.launch(source)
        assert d.points(source, 5, 10, 13, 14, 18, 19) == [True]*6
        d.go()
        previous = {}
        for line, name, variable, value in [
                (5, "nums", "i", "1"), (5, "nums", "i", "2"),
                (13, "twice", "n", "3"), (10, "add", "a", "3"),
                (14, "twice", "x", "5"), (10, "add", "a", "4"),
                (18, "stream", "value", "6"), (19, "stream", "value", "6")]:
            stack = d.stop("breakpoint")
            assert (stack[0]["line"],stack[0]["name"]) == (line,name), stack
            thread = d.req("threads")["threads"][0]
            if name != "add":
                ident = previous.setdefault(name,thread["xlangTaskId"])
                assert thread["xlangTaskId"] == ident
            else:
                assert len(stack) >= 3 and stack[1]["name"].startswith("[async]"), stack
            args = d.variables(d.scope("Arguments"))
            values = {**args, **d.variables(d.scope("Locals"))}
            assert values[variable] == value, values
            if line == 14:
                assert args["n"] == "3" and thread["xlangResume"] > 0, (args, thread)
            d.resume()
        assert d.finish().splitlines() == ["1","2","10","6","7"]


def breakpoint_cases(folder):
    source = folder / "main.xl"
    with Dap() as d:
        d.launch(source)
        bp = d.req("setFunctionBreakpoints", breakpoints=[{"name": "twice"}, {"name": "missing"}])
        assert [p["verified"] for p in bp["breakpoints"]] == [True, False]
        d.go()
        assert d.stop("breakpoint")[0]["name"] == "twice"
        assert d.variables(d.scope("Arguments"))["v"] == "5"
        d.req("xlang/runToCursor", source={"path":str(source)}, line=10)
        assert d.stop("breakpoint")[0]["line"] == 10
        d.resume()
        assert d.finish().splitlines() == ["11", "完成😀"]
    source = folder / "counter.xl"
    source.write_text("int i=0\nwhile i<6\n    i+=1\nend\nprintln(i)\n", encoding="utf8")
    with Dap() as d:
        d.launch(source)
        assert d.points(source, dict(line=3, logMessage="i={i}, next={i+1}", hitCondition="%2"),
                        dict(line=3, condition="i>=2", hitCondition="4")) == [True,True]
        d.go()
        assert d.stop("breakpoint")[0]["line"] == 3
        assert d.variables(d.scope("Globals"))["i"] == "3"
        d.resume()
        assert d.finish().splitlines() == ["i=1, next=2", "i=3, next=4", "i=5, next=6", "6"]


def attach_cases(folder):
    with Dap() as d:
        d.launch(folder / "main.xl", jit=True)
        assert d.points(folder/"helper.xl",2) == [True]
        d.go()
        assert d.stop("breakpoint")[0]["name"] == "twice"
        d.resume()
        assert d.finish().splitlines() == ["11", "完成😀"]
    lib = RUNTIME / ("xlc.dll" if os.name == "nt" else "libxlc.so")
    text = 'int n=42\nprintln(n)\n'
    source = folder / "动态脚本.xl"
    assert not source.exists()
    cmd = [sys.executable, Path(__file__).with_name("debugger_embedded_host.py"), lib, source, text]
    for dynamic in (True, False):
        if not dynamic:
            cmd = [XL, "run", folder/"main.xl", "--debug"]
        token = secrets.token_hex(16)
        p = subprocess.Popen(cmd, cwd=RUNTIME, stdout=subprocess.PIPE,stderr=subprocess.PIPE,
                             env=dict(os.environ, XLD_ATTACH=token, XLD_WAIT="1"))
        try:
            time.sleep(.5)
            assert p.poll() is None, p.communicate()
            with Dap() as d:
                d.start = d.send("attach", processId=p.pid, token=token, stopOnEntry=False)
                d.event("initialized")
                if dynamic:
                    virtual = d.req("loadedSources")["sources"][0]
                    assert virtual["sourceReference"] == 1, virtual
                    assert d.req("source", sourceReference=1)["content"] == text
                    assert d.points(source,2) == [True]
                else:
                    assert d.points(folder/"helper.xl",2) == [True]
                d.go()
                frames = d.stop("breakpoint")
                if dynamic:
                    assert frames[0]["source"]["sourceReference"] == 1
                    assert d.variables(d.scope("Globals"))["n"] == "42"
                    d.resume()
                    d.event("terminated")
                # Disconnect from the other stopped target without killing it.
            stdout, stderr = p.communicate(timeout=10)
            assert p.returncode == 0, stderr
            assert stdout.decode().splitlines() == (["42"] if dynamic else ["11","完成😀"])
        finally:
            if p.poll() is None:
                p.kill()
                p.wait()


def frame_cases(folder):
    source = folder / "recursion.xl"
    with Dap() as d:
        d.launch(source)
        assert d.points(source, 3) == [True]
        d.go()
        stack = d.stop("breakpoint")
        assert [f["name"] for f in stack] == ["sum"] * 4 + ["<top-level>"], stack
        for i, frame in enumerate(stack[:4]):
            assert d.req("evaluate", frameId=frame["id"], expression="n")["result"] == str(i)
        d.resume("stepOut")
        assert d.stop("step")[0]["line"] == 6
        assert d.variables(d.scope("Arguments"))["n"] == "1"
        d.resume()
        assert d.finish().strip() == "6"
    source = folder / "exports.xl"
    with Dap() as d:
        d.launch(source)
        assert d.points(source, 3) == [True]
        d.go()
        d.stop("breakpoint")
        globals_ref = d.scope("Globals")
        assert d.variables(globals_ref) == {"stock": "40", "capacity": "42"}
        d.req("setVariable", ok=False, variablesReference=globals_ref, name="capacity", value="0")
        d.req("setVariable", variablesReference=globals_ref, name="stock", value="stock+1")
        d.resume()
        assert d.finish().splitlines() == ["41", "42"]


def execution_cases(folder):
    console = folder / "input.xl"
    console.write_text('println(console.readLine() ?? "EOF")\nprintln(console.readLine() ?? "EOF")\n', encoding="utf8")
    with Dap() as d:
        d.launch(console)
        d.go()
        text = "你好！😀\n"
        assert d.req("xlang/input", text=text)["bytesWritten"] == len(text.encode())
        d.req("xlang/input", eof=True)
        assert d.finish().splitlines() == ["你好！😀", "EOF"]
    with Dap() as d:
        d.launch(console)
        d.go()
        d.req("xlang/input", ok=False, text="x"*4097)
        d.req("terminate")
        d.finish(130)
    changed = folder / "changed.xl"
    changed.write_text("println(1)\n", encoding="utf8")
    with Dap() as d:
        d.launch(changed)
        changed.write_text("println(2)\n", encoding="utf8")
        assert d.points(changed,1) == [False]
        d.go()
        assert d.finish().strip() == "1"
    loop = folder / "loop.xl"
    with Dap() as d:
        d.launch(loop, stopOnEntry=True)
        d.go()
        assert d.stop("entry")[0]["line"] == 1
        d.resume()
        time.sleep(.03)
        assert d.points(loop, 3) == [True]
        assert d.stop("breakpoint")[0]["line"] == 3
        i = int(d.variables(d.scope("Globals"))["i"])
        d.resume()
        assert d.stop("breakpoint")[0]["line"] == 3
        assert int(d.variables(d.scope("Globals"))["i"]) == i+1
        assert d.points(loop) == []
        d.resume()
        time.sleep(.03)
        d.req("pause", threadId=d.tid)
        assert d.stop("pause")[0]["line"] in (2, 3)
        d.req("terminate")
        d.finish(130)
    with Dap() as d:
        d.launch(folder/"caught.xl")
        d.req("setExceptionBreakpoints", filters=["raised"])
        d.go()
        assert d.stop("exception")[0]["line"] == 3
        info = d.req("exceptionInfo", threadId=d.tid)
        assert info["breakMode"] == "always" and "调试异常" in info["description"], info
        d.resume()
        assert d.finish().splitlines() == ["caught", "done"]
    broken = folder/"broken.xl"
    broken.write_text('throw "unhandled"\n', encoding="utf8")
    with Dap() as d:
        d.launch(broken)
        d.req("setExceptionBreakpoints", filters=["uncaught"])
        d.go()
        assert d.stop("exception")[0]["line"] == 1
        assert d.req("exceptionInfo", threadId=d.tid)["breakMode"] == "unhandled"
        d.resume()
        assert "unhandled" in d.finish(None)
    broken.write_text("int = \n", encoding="utf8")
    with Dap() as d:
        d.req("launch", ok=False, program=str(broken))
        assert d.finish(None)
    plain = folder / "plain.exe"
    subprocess.run([XL, "build", folder / "main.xl", "-o", plain], cwd=RUNTIME,
                   capture_output=True, timeout=25, check=True)
    assert b"XLD_PIPE" not in plain.read_bytes()
    assert subprocess.check_output([plain], timeout=5).decode().splitlines() == ["11", "完成😀"]


def check():
    with tempfile.TemporaryDirectory(prefix="调试 空格 ") as temp:
        folder = Path(temp)
        for f in FIX.iterdir():
            if f.is_file():
                (folder / f.name).write_bytes(f.read_text(encoding="utf8").replace("\n", "\r\n").encode())
        project_case(folder)
        for other in (False, True):
            source_case(folder, other)
        frame_cases(folder)
        execution_cases(folder)
        inspect_values(folder)
        breakpoint_cases(folder)
        task_cases(folder)
        attach_cases(folder)
        p = subprocess.run([XL, "dbg", folder/"main.xl", "--break", "helper.xl:2"], cwd=RUNTIME,
                           input=b"bt\nvars\nn\nvars\nc\n", capture_output=True, timeout=25)
        assert p.returncode == 0, p.stderr
        assert all(x in p.stdout for x in [b"#1 <top-level>", b"int v = 5", b"result = 10"]), p.stdout
    print("Debugger OK: DAP, CLI, project, macros, UTF-8, recursion, steps, exceptions, I/O, "
          "conditions, edits, async, generators, JIT, attach, embedded sources and plain build.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--xl", type=Path, default=XL)
    XL = parser.parse_args().xl.resolve()
    RUNTIME = XL.parent
    check()
