"""Check the xwork amalgamation against upstream and xlang headers, without linking or executing tools."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess

from check_xjwt import ROOT, run, sha256
from inventory_xrt_extlibs import inventory, render
from snapshot_xrt_extlibs import collect, read_blobs
from xrt_declaration_probe import declaration_probe


PRODUCTS = ("xwork", "xllm-session", "xllm", "xhttp-client", "xhttp-policy", "xhttp")
FAMILIES = ("xwork", "xrt", "xllm", "xhttp")
HOST = ROOT / "src/runtime/xl6_host_xrt_symbols.h"


def materialize(repo, ref, out):
    snapshot = collect(repo, ref)
    paths = ["single/xrt.h", "LICENSE", "config/modules.json"]
    features, headers = [], []
    for name in PRODUCTS:
        product = snapshot["products"][name]
        feature = f"extlibs/{name}/include/{name}/features.h"
        paths.extend((feature, product["implementationHeader"]["path"], product["manifest"]["path"],
                      product["declarationHeader"]["path"]))
        features.append(f'#include "{feature}"')
        headers.append(f'#include "single/extlibs/{name}.h"')
    # Separate xwork objects need the same inline deadline helpers as
    # extlibs/xwork/src/internal/xwork_internal.h. Do not link another xllm.
    clock = "extlibs/xllm/src/internal/xllm_time.h"
    paths.extend((clock, "extlibs/xwork/src/internal/xwork_internal.h"))
    blobs = read_blobs(repo, snapshot["revision"], paths)
    if (blobs[clock].strip() not in blobs["single/extlibs/xllm.h"]
            or b'../../../xllm/src/internal/xllm_time.h' not in blobs["extlibs/xwork/src/internal/xwork_internal.h"]):
        raise ValueError("review xwork deadline dependency")
    for path, data in blobs.items():
        target = out / path
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(data)
    desc = snapshot["products"]["xwork"]["declarationHeader"]
    table = dict(product="xwork", revision=snapshot["revision"], header=desc,
                 **inventory(blobs[desc["path"]].decode("utf8")))
    (out / "inventory.json").write_bytes(render(table))
    source = ["#define XWORK_MODULE_ALL", *features, "#include <xrt.h>", f'#include "{clock}"',
              *reversed(headers[1:]), "#ifndef XL_ABI_ONLY", "#define XWORK_IMPLEMENTATION", "#endif", headers[0]]
    (out / "xwork.c").write_text("\n".join(source) + "\n", encoding="utf8", newline="\n")
    probe = declaration_probe(table, {}, include='#include "xwork.c"', api="XRT_API")
    (out / "abi.c").write_text(probe, encoding="utf8", newline="\n")
    return snapshot, table, {p: hashlib.sha256(b).hexdigest() for p, b in blobs.items()}


def dependency_symbols(snapshot, out):
    owners = {}
    for product in PRODUCTS[1:]:
        header = snapshot["products"][product]["declarationHeader"]
        for key in inventory((out / header["path"]).read_text(encoding="utf8"))["functions"]:
            owners.setdefault(key, []).append(product)
    return owners


def model_objects(flags, out, env, name):
    # Both APIs declare the two estimators. Only an actual definition identifies
    # the provider. Compile each dependency independently against the same core.
    definitions, hashes = {}, {}
    for product in ("xllm", "xllm-session"):
        obj = out / f"{name}-{product}.o"
        marker = product.upper().replace("-", "_") + "_IMPLEMENTATION"
        run([*flags, "-DXL_ABI_ONLY", "-D" + marker, "-c", "xwork.c", "-o", obj], out, env, timeout=180)
        dump = run(["nm", "-g", "--defined-only", obj], out, env)
        definitions[product] = set(re.findall(r"^\w+\s+T\s+(xllm[A-Z]\w+)$", dump, re.M))
        hashes[product] = sha256(obj)
    return definitions, hashes


def negative_tests(flags, out, env):
    changes = {
        "output": ("void expected_xworkErrorInit(xwork_error*", "void expected_xworkErrorInit(xwork_error**"),
        "callback": ("bool (*expected_xwork_mcp_authorization_fn)", "int (*expected_xwork_mcp_authorization_fn)"),
        "transport": ("expected_XWORK_MCP_TRANSPORT_SSE = 2", "expected_XWORK_MCP_TRANSPORT_SSE = 3"),
        "message": ("char sMessage[1024];", "char sMessage[1023];"),
        "model": ("bool (*expected_xwork_model_acquire_fn)", "int (*expected_xwork_model_acquire_fn)"),
        "skill": ("*expected_xworkSkillParse(const char *Text", "*expected_xworkSkillParse(char *Text"),
        "execution": ("char sExecutionId[65];", "char sExecutionId[64];"),
        "route": ("uint32_t uOutputLimit;", "uint64_t uOutputLimit;"),
        "version": ('__builtin_memcmp(XWORK_VERSION_TEXT, "4.0.0"', '__builtin_memcmp(XWORK_VERSION_TEXT, "4.0.1"'),
    }
    probe = (out / "abi.c").read_text(encoding="utf8")
    cmd = [*flags, "-DXL_ABI_ONLY", "-fsyntax-only"]
    run([*cmd, "abi.c"], out, env)
    results = {}
    for name, (before, after) in changes.items():
        if before not in probe:
            raise ValueError(f"review {name} negative probe")
        path, log = out / (name + ".c"), out / (name + ".log")
        path.write_text(probe.replace(before, after, 1), encoding="utf8", newline="\n")
        proc = subprocess.run([*cmd, path], cwd=out, env=env, capture_output=True, timeout=90)
        log.write_bytes(proc.stdout + proc.stderr)
        if not proc.returncode or b"static assertion failed" not in proc.stderr:
            raise ValueError(f"missing static assertion for {name}")
        results[name] = dict(sourceSha256=sha256(path), diagnosticSha256=sha256(log))
    return results


def check(repo, ref, sdk, out):
    out.mkdir(parents=True)
    snapshot, table, inputs = materialize(repo, ref, out)
    env = dict(os.environ, LC_ALL="C")
    catalog = set(re.findall(r"^XL6_HOST_XRT_SYMBOL\((\w+)\)$", HOST.read_text(encoding="utf8"), re.M))
    if not catalog:
        raise ValueError("empty host catalog")
    owners = dependency_symbols(snapshot, out)
    reports = {}
    for name, include in (("upstream", out / "single"), ("xl", sdk)):
        flags = ["gcc", "-std=gnu11", "-Wall", "-Wextra", "-Werror", "-I", include]
        run([*flags, "-fsyntax-only", "abi.c"], out, env, timeout=180)
        obj = out / (name + ".o")
        run([*flags, "-O2", "-c", "xwork.c", "-o", obj], out, env, timeout=300)
        defined = run(["nm", "-g", "--defined-only", obj], out, env)
        public = sorted(set(re.findall(r"^\w+\s+T\s+(xwork[A-Z]\w+)$", defined, re.M)))
        if delta := set(public) ^ table["functions"].keys():
            raise ValueError(f"{name} xwork export difference: {sorted(delta)}")
        unresolved = run(["nm", "-u", obj], out, env)
        names = set(re.findall(r"^\s*U\s+(?:__imp_)?(\w+)$", unresolved, re.M))
        imports = {prefix: sorted(k for k in names if k.startswith(prefix)) for prefix in FAMILIES}
        if imports["xwork"] or not imports["xrt"]:
            raise ValueError(f"review xwork imports: {imports}")
        providers = {p: [] for p in PRODUCTS[1:]}
        providers["host"] = []
        definitions, hashes = model_objects(flags, out, env, name)
        repeated = {}
        for symbol in sorted(set().union(*imports.values())):
            sources = owners.get(symbol, []) + (["host"] if symbol in catalog else [])
            if symbol.startswith("xllm"):
                if len(sources) > 1:
                    repeated[symbol] = sources
                actual = [p for p, symbols in definitions.items() if symbol in symbols]
                if len(actual) != 1 or actual[0] not in sources:
                    raise ValueError(f"review definitions of {symbol}: {actual}")
                sources = actual
            if len(sources) != 1:
                raise ValueError(f"review providers of {symbol}: {sources}")
            providers[sources[0]].append(symbol)
        internal = sorted(set(re.findall(r"^\w+\s+T\s+(xwork__\w+)$", defined, re.M)))
        reports[name] = dict(coreSha256=sha256(include / "xrt.h"), objectSha256=sha256(obj), imports=imports,
                             other=sorted(names.difference(*imports.values())), exports=public,
                             providers=providers, internalDefinitions=internal,
                             modelObjectSha256=hashes, repeatedDeclarations=repeated)
        if name == "xl":
            reports[name]["negative"] = negative_tests(flags, out, env)
    result = dict(revision=table["revision"], productTree=snapshot["products"]["xwork"]["tree"],
                  inputs=inputs, hostSha256=sha256(HOST), inventorySha256=sha256(out / "inventory.json"),
                  probeSha256=sha256(out / "abi.c"), unitSha256=sha256(out / "xwork.c"),
                  toolSha256=sha256(Path(__file__)), compiler=run(["gcc", "--version"], out, env).splitlines()[0],
                  counts={key: len(table[key]) for key in ("functions", "records", "aliases", "enumerators",
                                                           "macros", "callbacks", "callbackFields")},
                  fields=sum(len(r[0].get("fieldDeclarations", [])) for r in table["records"].values()),
                  objects=reports, scope="C types and unlinked objects only. No xlang calls or deployed package.")
    (out / "report.json").write_bytes(render(result))
    for name, row in reports.items():
        print(name, len(row["exports"]), "public definitions", {p: len(v) for p, v in row["providers"].items()})


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("xrt", "sdk", "out"):
        parser.add_argument("--" + name, type=Path, required=True)
    parser.add_argument("--ref", required=True)
    args = parser.parse_args()
    try:
        check(args.xrt.resolve(), args.ref, args.sdk.resolve(), args.out.resolve())
    except (ValueError, KeyError, OSError, RuntimeError, subprocess.SubprocessError) as error:
        parser.exit(1, f"xwork ABI probe failed: {error}\n")


if __name__ == "__main__":
    main()
