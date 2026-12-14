"""Compare XRT mail link requirements to actual JIT and standalone symbol resolution."""

from pathlib import Path
import argparse
import hashlib
import json
import os
import re
import subprocess
import sys

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[3]
sys.path.insert(0, str(ROOT / "tools"))
from check_xmail_products import DEADLINES, HOST, PRODUCTS, full_source, resident_symbols
from check_xjwt import run, sha256
from stage_xjwt_dynamic import xrt_imports


def check(xrt, ref, xl, out):
    out.mkdir(parents=True)
    env = dict(os.environ, XLANG_PACKAGE_PATH=str(HERE))
    revision = run(["git", "rev-parse", "--verify", ref + "^{commit}"], xrt, env).strip()
    files = {}

    def extract(name, target):
        data = subprocess.check_output(["git", "show", revision + ":" + name], cwd=xrt)
        files[name] = hashlib.sha256(data).hexdigest()
        target.parent.mkdir(exist_ok=True, parents=True)
        target.write_bytes(data)

    extract("single/xrt.h", out / "xrt.h")
    detail = out / "xrt/detail/wait.h"
    extract("include/xrt/detail/wait.h", detail)
    for key in PRODUCTS:
        extract(f"single/extlibs/{key}.h", out / f"{key}.h")
    if sha256(out / "xmail.h") != sha256(ROOT / "lib/bindings/xmail/vendor/xmail.h"):
        raise ValueError("mail product header differs from current candidate")
    core = (out / "xrt.h").read_text(encoding="utf8")
    public = core.split("#if defined(XRT_IMPLEMENTATION) && !defined(XRT_IMPLEMENTATION_ONCE)", 1)[0]
    private = detail.read_text(encoding="utf8")
    for symbol in DEADLINES:
        decl, = re.findall(r"^XRT_API \S+ " + symbol + r"\([^;{}]+\);", core, re.M)
        if decl in public or decl not in private or "double iDeadline" not in decl:
            raise ValueError(f"review changed deadline contract {symbol}")

    flags = ["gcc", "-std=gnu11", "-Wall", "-Wextra", "-Werror", "-O2", "-I", out]
    # Use the same module closure on both sides. Omit the diagnostic declarations
    # from full_source, then supply the actual upstream wait.h for the control.
    unit = full_source("xmail", out, out)
    prefix, implementation = unit.split("#include <xrt.h>\n")
    public_unit = prefix + "#include <xrt.h>\n#define XMAIL_MODULE_ALL" + implementation.split("#define XMAIL_MODULE_ALL")[1]
    (out / "public.c").write_text(public_unit, encoding="utf8", newline="\n")
    negative = subprocess.run([*flags, "-fsyntax-only", "public.c"], cwd=out, env=dict(env, LC_ALL="C"),
                              capture_output=True, timeout=180)
    (out / "public.log").write_bytes(negative.stdout + negative.stderr)
    if not negative.returncode or not all(name.encode() in negative.stderr for name in DEADLINES):
        raise ValueError("review the public-only compilation outcome")
    units = {}
    for name in PRODUCTS:
        text = (public_unit.replace("#include <xrt.h>", "#include <xrt.h>\n#include <xrt/detail/wait.h>")
                if name == "xmail" else full_source(name, out, out))
        src = out / (name + ".c")
        src.write_text(text, encoding="utf8", newline="\n")
        obj = out / (name + ".o")
        run([*flags, "-c", src, "-o", obj], out, env, timeout=240)
        units[name] = dict(sourceSha256=sha256(src), objectSha256=sha256(obj), imports=xrt_imports(obj, out, env))
    combined = out / "family.o"
    run(["gcc", "-r", *(name + ".o" for name in PRODUCTS), "-o", combined], out, env)
    imports = set(xrt_imports(combined, out, env))
    if imports - resident_symbols() != set(DEADLINES):
        raise ValueError("review remaining Core imports")
    host = xl.parent / ("xl.dll" if os.name == "nt" else "libxl.so")
    exports = run(["objdump", "-p", host] if os.name == "nt" else ["nm", "-D", "--defined-only", host], out, env)
    exported = [name for name in DEADLINES if re.search(r"\b" + name + r"$", exports, re.M)]
    main = HERE / "main.xl"
    jit = run([xl, "run", main], out, env, timeout=180)
    image = out / ("probe.exe" if os.name == "nt" else "probe")
    inputs = out / "inputs.json"
    run([xl, "build", main, "--input-report", inputs, "-o", image], out, env, timeout=240)
    proof = json.loads(inputs.read_bytes())
    paths = {Path(row["path"]).resolve(): row.get("sha256", "").lower() for row in proof["files"]}
    sources = [main, *(p for p in (HERE / "mailprobe").rglob("*") if p.is_file())]
    if not proof["complete"] or not all(paths.get(p) == sha256(p) for p in sources):
        raise ValueError("incomplete probe input report")
    aot = run([image], out, env, timeout=60)
    expected = ["connect false", "receive false", "wait false"]
    if jit.splitlines() != expected or aot.splitlines() != expected:
        raise ValueError(f"review changed runtime results {jit!r}, {aot!r}")
    result = dict(revision=revision, upstreamSha256=files, gcc=run(["gcc", "--version"], out, env).splitlines()[0],
                  compilerSha256=sha256(xl), hostBinarySha256=sha256(host), hostCatalogSha256=sha256(HOST),
                  publicDiagnosticSha256=sha256(out / "public.log"), publicSourceSha256=sha256(out / "public.c"),
                  units=units, combinedSha256=sha256(combined), imports=sorted(imports), missing=sorted(imports - resident_symbols()),
                  nativeExports=exported, jit=jit.splitlines(), standalone=aot.splitlines(),
                  inputsSha256=sha256(inputs), standaloneSha256=sha256(image), evidenceRoot=out.as_posix(),
                  sourcesSha256={p.relative_to(ROOT).as_posix(): sha256(p) for p in [
                      *sources, Path(__file__).resolve(), ROOT / "tools/check_xmail_products.py",
                      ROOT / "tools/check_xjwt.py", ROOT / "tools/stage_xjwt_dynamic.py"]})
    (out / "report.json").write_text(json.dumps(result, indent=2) + "\n", encoding="utf8")
    print("Unresolved", result["missing"], "native exports", exported)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ("--xrt", "--xl", "--out"):
        parser.add_argument(arg, type=Path, required=True)
    parser.add_argument("--ref", default="9d278380fa449e1a74f503bf25de74652bab9232")
    args = parser.parse_args()
    check(args.xrt.resolve(), args.ref, args.xl.resolve(), args.out.resolve())
