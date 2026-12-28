"""Check XACME's offline lessons and measure the resident provider registry."""

import argparse
import json
import os
from pathlib import Path
import sys

from check_xhttp_native import ENGINE_NAMES
from check_xhttp_server_bench import order, summarize
from check_xjwt import ROOT, binary_imports, run, sha256
from inventory_xrt_extlibs import BASELINE


PACKAGE = ROOT / "lib/bindings/xacme"
CASES = {
    "examples/registry.xl": "5\nali\ncf\ntencent\naws\nhuawei",
    "examples/find_provider.xl": "tencent 2\nlocal-only unavailable",
    "examples/settings.xl": "30000 120000\ntrue",
    "examples/local_callback.xl": "true\nfalse",
    "examples/propagation.xl": "true\ntrue",
    "examples/cert_origin.xl": "unknown\nnew chain\nhttps://ca.example.test/directory",
    "examples/update_grant.xl": "chain 1\nchain 2\n*.example.test",
    "examples/account_store.xl": "true\ntrue",
    "test/store_versions.xl": "xacme store versions passed",
    "test/callback_retry.xl": "xacme callback retry passed",
    "test/providers.xl": "five DNS providers validated and released offline",
    "test/registry.xl": "xacme allocation and retry passed",
}


def verify_package(package):
    baseline = json.loads(BASELINE.read_bytes())
    source = json.loads((package / "upstream/source.json").read_bytes())
    product = baseline["products"]["xacme"]
    if source["revision"] != baseline["revision"]:
        raise ValueError("stale XACME snapshot")
    for spec in [product["implementationHeader"], product["declarationHeader"], product["manifest"], baseline["rootLicense"]]:
        key = Path(spec["path"]).name
        if source["files"][key] != {"source": spec["path"], "sha256": spec["sha256"]}:
            raise ValueError(f"wrong XACME input {key}")
    for key, spec in source["files"].items():
        if sha256(package / "upstream" / key) != spec["sha256"]:
            raise ValueError(f"modified XACME input {key}")
    # Only lessons ship with a source package. Keep regression programs in
    # the repository and check the selected package in each input report.
    lessons = [rel for rel in CASES if rel.startswith("examples/")]
    for path in ("xlang.package.json", "api-map.json", "src/xacme.xl", "include/xacme_provider.h",
                 "native/xacme_impl.c", *lessons):
        if (package / path).read_text(encoding="utf8") != (PACKAGE / path).read_text(encoding="utf8"):
            raise ValueError(f"stale XACME candidate {path}")


def check(xl, out, source, pairs, warm):
    package = PACKAGE if source else xl.parent / "extlibs/xacme"
    verify_package(package)
    out.mkdir(parents=True)
    env = {k: v for k, v in os.environ.items() if k != "XLANG_PACKAGE_PATH" and not k.startswith("XACME_")}
    compile_env = dict(env, XLANG_PACKAGE_PATH=str(package.parent)) if source else env
    run([sys.executable, "-B", ROOT / "tools/check_xacme_api.py", "--package", package], out, env)
    tools = ("xl.dll", "xlc.dll") if os.name == "nt" else ("libxl.so", "libxlc.so")
    result = dict(compiler=run([xl, "--version"], out, env), compilerSha256=sha256(xl),
                  toolchain={path: sha256(xl.parent / path) for path in tools}, source=source,
                  revision=json.loads(BASELINE.read_bytes())["revision"], cases={})

    def build(work, program, sidecars=()):
        work.mkdir()
        image = work / ("check.exe" if os.name == "nt" else "check")
        inputs = work / "inputs.json"
        run([xl, "build", program, *sidecars, "--input-report", inputs, "-o", image], work, compile_env, timeout=360)
        info = json.loads(inputs.read_bytes())
        paths = {Path(row["path"]).resolve(): row["sha256"].lower() for row in info["files"]}
        if not info["complete"] or bool(info.get("XLANG_PACKAGE_PATH")) != source:
            raise ValueError("unexpected XACME package selection")
        required = [program, package / "xlang.package.json", package / "src/xacme.xl"]
        if sidecars or program.name == "find_provider.xl" or program == PACKAGE / "test/registry.xl":
            required.append(package / "include/xacme_provider.h")
        if sidecars:
            required += [program.parent / "reference.c", program.parent / "reference.h",
                         package / "upstream/xacme_decl.h"]
        for path in required:
            if paths.get(path.resolve()) != sha256(path):
                raise ValueError(f"wrong compiler input {path}")
        imports = binary_imports(image, work, env, run)
        if ENGINE_NAMES.intersection(name.lower() for name in imports):
            raise ValueError(f"standalone depends on engine {imports}")
        return image, dict(imageSha256=sha256(image), inputsSha256=sha256(inputs), imports=imports)

    for rel, expected in CASES.items():
        program = (PACKAGE if rel.startswith("test/") else package) / rel
        work = out / Path(rel).stem
        if work.name == "registry":
            work = out / (Path(rel).parent.name + "-registry")
        jit = run([xl, "run", program], out, compile_env, expected)
        image, case = build(work, program)
        case.update(programSha256=sha256(program), jit=jit, standalone=run([image], work, env, expected))
        result["cases"][rel] = case
        print(rel, "qualified", flush=True)

    if pairs:
        work = out / "bench"
        bench = PACKAGE / "bench"
        image, proof = build(work, bench / "workload.xl", [
            bench / "reference.c", "--inc-path", bench, "--inc-path", package / "upstream"])
        proof.update(pairs=pairs, warm=warm, scenarios={})
        for mode in ("count", "id", "index", "missing"):
            raw = work / (mode + ".jsonl")
            with raw.open("x", encoding="utf8", newline="\n") as stream:
                for pair, kind in order(pairs):
                    stdout = run([image, kind, str(warm), mode], work, env)
                    print(json.dumps(dict(pair=pair, kind=kind, stdout=stdout)), file=stream)
            proof["scenarios"][mode] = dict(samplesSha256=sha256(raw), measurements=summarize(raw, pairs, warm))
        result["benchmark"] = proof
    (out / "report.json").write_text(json.dumps(result, indent=2) + "\n", encoding="utf8", newline="\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", required=True, type=Path)
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("--source", action="store_true")
    parser.add_argument("--pairs", type=int, default=0, help="0 skips the separate benchmark")
    parser.add_argument("--warm", type=int, default=1000)
    args = parser.parse_args()
    if args.pairs < 0 or not 0 < args.warm <= 100000:
        parser.error("invalid number of process pairs or warm calls")
    check(args.xl.resolve(), args.out.resolve(), args.source, args.pairs, args.warm)
