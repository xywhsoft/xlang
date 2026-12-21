"""Verify borrowed managed getter code generation and receiver lifetime offline."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def check_calls(code):
    functions = re.split(r"(?m)^static ", code)
    accessors = [body for body in functions if " = managed_const_read(" in body]
    direct, = [body for body in accessors
               if re.search(r"^[^\n]*\(XL6_ForeignView\* \w+\)\s*\{", body)]
    if "xl6ForeignViewCopyValueV1(" in direct or "xl6ForeignViewDropValueV1(" in direct:
        raise ValueError("stable getter receiver gained a redundant owner")
    captured, = [body for body in accessors if "void* environment" in body.split("{", 1)[0]]
    if "xl6ForeignViewCopyValueV1(" not in captured:
        raise ValueError("captured receiver lost its protection")
    indexed = [body for body in functions if " = managed_const_item(" in body]
    if len(accessors) != 3 or len(indexed) != 2:
        raise ValueError("unexpected fixture call sites")
    for body in accessors + indexed:
        call = body.index(" = managed_const_")
        if ("xl6ForeignViewCallBeginV1(" not in body[:call]
                or "xl6ForeignViewCallEndV1(" not in body[call:]):
            raise ValueError("missing native view admission or cleanup")
    return len(accessors) + len(indexed)


def verify(root, xl, out, timeout):
    out.mkdir(parents=True)
    test = root / "test/cases"
    src = test / "foreign_getter_borrow.xl"
    provider = test / "foreign_managed_view_native.c"
    args = [src, provider, "--inc-path", root]
    env = dict(os.environ)
    env.pop("XLANG_PACKAGE_PATH", None)
    env.pop("XLANG_SDK_ROOT", None)

    def run(cmd):
        result = subprocess.run(cmd, cwd=root, env=env, timeout=timeout, check=True,
                                stdout=subprocess.PIPE, text=True)
        return result.stdout.strip()

    generated = out / "borrow.c"
    run([xl, "cgen", *args, "--emit", generated])
    calls = check_calls(generated.read_text(encoding="utf-8-sig"))
    jit = run([xl, "run", *args])
    exe = out / ("borrow.exe" if os.name == "nt" else "borrow")
    run([xl, "build", *args, "-o", exe])
    standalone = run([exe])
    if jit != "managed getter lifetime passed" or standalone != jit:
        raise ValueError((jit, standalone))
    sources = [src, src.with_suffix(".h"), provider, test / "foreign_managed_view.h",
               test / "foreign_expanded_calls.h"]
    result = dict(compiler=digest(xl), sources={f.name: digest(f) for f in sources},
                  admittedCalls=calls, jit=jit, standalone=standalone,
                  generated=digest(generated), image=digest(exe))
    (out / "report.json").write_text(json.dumps(result, indent=2) + "\n", encoding="utf8")
    return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=Path(__file__).resolve().parents[1])
    parser.add_argument("--xl", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--timeout", type=int, default=240)
    options = parser.parse_args()
    print(json.dumps(verify(options.root.resolve(), options.xl.resolve(),
                            options.out.resolve(), options.timeout)))
