"""Verify typed XRPC method registration and reproduce the two direct input gaps."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess


HEADER = '''import "xrpc" as rpc

func answer(rpc.Request request, rpc.Reply reply) as c_int
    reply.result("true")
    return rpc.HANDLED
end
'''
RECORD = '''
class Entry
    rpc.DispatchCall handler

    create(rpc.DispatchCall handler)
        self.handler = handler
    end
end
'''
CASES = {
    "array": (HEADER + '''
func main(...) as int
    array<rpc.DispatchCall> calls = [answer]
    println(calls.length)
    return 0
end
''', "Array construction requires a complete native Sequence recipe"),
    "field": (HEADER + RECORD + '''
func main(...) as int
    auto bindings = rpc.MethodBindings.allocate(c_size(1))
    auto entry = Entry(answer)
    bindings.append(entry.handler)
    return 0
end
''', "XLIR class function field projection has no exact nullable or non-null callable ABI"),
    "control": (HEADER + '''
func main(...) as int
    auto bindings = rpc.MethodBindings.allocate(c_size(1))
    bindings.append(answer)
    auto methods = rpc.Methods.open(bindings, ["ping"])
    auto kept = methods.retain()
    methods.close()
    assert kept.info().Methods == 1
    kept.close()
    println("retained")
    return 0
end
''', "retained"),
}


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def check(xl, out):
    out.mkdir(parents=True)
    env = dict(os.environ)
    env.pop("XLANG_PACKAGE_PATH", None)
    report = dict(compilerSha256=sha(xl), harnessSha256=sha(Path(__file__)), results={})
    for case, (program, expected) in CASES.items():
        entry = out / (case + ".xl")
        entry.write_text(program, encoding="utf8", newline="\n")
        for mode in ("static", "dynamic"):
            key = case + "-" + mode
            cmd = [xl, "run", entry, "--native-linkage", mode]
            result = subprocess.run(cmd, cwd=out, env=env, capture_output=True, timeout=120)
            log = out / (key + ".log")
            log.write_bytes(result.stdout + result.stderr)
            if case == "control":
                valid = result.returncode == 0 and result.stdout.strip() == expected.encode()
            else:
                valid = result.returncode != 0 and ("[checked] " + expected).encode() in log.read_bytes()
            if not valid:
                raise RuntimeError(f"{key} needs review\n{log.read_text(errors='replace')}")
            report["results"][key] = dict(status=result.returncode, sourceSha256=sha(entry), logSha256=sha(log))
            print(key, result.returncode)
    generated = out / "control.generated.c"
    subprocess.run([xl, "cgen", out / "control.xl", "--emit", generated], cwd=out, env=env, check=True, timeout=120)
    body = generated.read_text(encoding="utf8")
    for token in ("xlir_xvalue_object_get_literal_or_null(", "xl6ForeignViewUnboxV1(", "xl6RpcMethodsRetain("):
        if token not in body:
            raise RuntimeError("review method reference lowering")
    report["generatedSha256"] = sha(generated)
    (out / "report.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf8", newline="\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ("xl", "out"):
        parser.add_argument("--" + arg, type=Path, required=True)
    args = parser.parse_args()
    check(args.xl.resolve(), args.out.resolve())
