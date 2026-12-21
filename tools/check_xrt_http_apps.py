"""Check six HTTP app examples using only the SDK's installed XRT packages."""

import argparse
import json
import os
from pathlib import Path

from check_xjwt import ROOT, binary_imports, run, sha256


HTTP = ("xhttp",)
BOTH = (*HTTP, "xhttp-client", "xhttp-policy", "xhttp-server")
CASES = {
    "stdlib_url": (HTTP, "url=ok"),
    "stdlib_query": (HTTP, "query=ok"),
    "url_batch_builder": (HTTP, "https://example.com/app/api/search?keyword=xlang+demo6&page=1"),
    "stdlib_http_client": (BOTH, "200 11 stream-body"),
    "stdlib_http_server": (BOTH, "200 user 42 xlang\n200 user 7 guest\n200 alice bob\n415 expected form"),
    "stdlib_http_server_app": (HTTP + ("xhttp-server",),
                               "www.example first app\nAPI.example:8080 host app\n"
                               "api.example second app\napi.example first app"),
}


def verify(xl, directory, out, timeout=240):
    env = dict(os.environ)
    for key in ("XLANG_SDK_ROOT", "XLANG_PACKAGE_PATH"):
        env.pop(key, None)
    packages = xl.parent / "extlibs"
    out.mkdir(parents=True, exist_ok=False)
    results = {}

    def execute(command, cwd, env, expected=None):
        return run(command, cwd, env, expected, timeout=timeout)

    for name, (dependencies, expected) in CASES.items():
        work = out / name
        work.mkdir()
        source = directory / (name + ".xl")
        image = work / ("example.exe" if os.name == "nt" else "example")
        report = work / "inputs.json"
        execute([xl, "check", source], work, env, "ok")
        jit = execute([xl, "run", source], work, env, expected)
        execute([xl, "build", source, "--input-report", report, "-o", image], work, env)

        data = json.loads(report.read_bytes())
        if not data["complete"] or data.get("XLANG_PACKAGE_PATH"):
            raise ValueError(f"{name}: expected complete SDK inputs without a package override")
        inputs = {Path(row["path"]).resolve(): row.get("sha256", "").lower() for row in data["files"]}
        manifests = {packages / n / "xlang.package.json" for n in dependencies}
        if manifests != {p for p in inputs if p.name == "xlang.package.json"}:
            raise ValueError(f"{name}: unexpected package selection")
        for path in manifests | {source}:
            if inputs.get(path) != sha256(path):
                raise ValueError(f"{name}: input mismatch for {path}")

        imports = binary_imports(image, work, env, execute)
        if not imports or {"xl.dll", "xlc.dll", "libxl.so", "libxlc.so"} & {k.lower() for k in imports}:
            raise ValueError(f"{name}: unexpected standalone imports {imports}")
        aot = execute([image], work, env, expected)
        results[name] = dict(jit=jit, aot=aot, imports=imports, sourceSha256=sha256(source),
                             inputsSha256=sha256(report), imageSha256=sha256(image),
                             manifests={p.parent.name: inputs[p] for p in sorted(manifests)})
        print(name, "passed", flush=True)

    result = dict(compilerSha256=sha256(xl), cases=results)
    (out / "report.json").write_text(json.dumps(result, indent=2) + "\n", encoding="utf8")
    return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", type=Path, required=True)
    parser.add_argument("--examples", type=Path, default=ROOT / "examples/http_apps")
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--timeout", type=int, default=240)
    args = parser.parse_args()
    verify(args.xl.resolve(), args.examples.resolve(), args.out.resolve(), args.timeout)
