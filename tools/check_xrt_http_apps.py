"""Check six HTTP app examples using only the SDK's installed XRT packages."""

import argparse
import json
import os
from pathlib import Path
from tempfile import TemporaryDirectory

from check_xjwt import ROOT, binary_imports, run, sha256
from check_xrt_package_inputs import member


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


def selected_packages(packages, dependencies, inputs, *, dynamic=False):
    """Match static (automatic AOT) or explicit dynamic inputs to this installation."""
    manifests = {}
    variants = {}
    providers = {}
    for package in dependencies:
        root = packages / package
        main = member(root, "xlang.package.json")
        data = json.loads(main.read_bytes())
        if data["name"] != package:
            raise ValueError(f"unexpected package name for {package}")
        manifests[main] = sha256(main)
        native = data.get("native")
        # Older source manifests carry this empty descriptor even when the
        # HTTP dependencies are installed as native archives.
        if not native or native == {"singleton": False, "loadName": "", "version": ""}:
            continue
        if dynamic:
            if native.get("linkage") != "dynamic" or len(data["links"]) != 1:
                raise ValueError(f"{package} has no dynamic provider")
            image = member(root, data["links"][0].removeprefix("./"))
            providers[package] = sha256(image)
            if (image.name != native["loadName"] or providers[package] != native["sha256"]
                    or inputs.get(image.resolve()) != providers[package]):
                raise ValueError(f"{package} did not link its installed dynamic provider")
            continue
        if not native.get("variants", {}).get("static"):
            raise ValueError(f"{package} has no static variant")
        key = native["variants"]["static"]
        other = member(root, key)
        variant = json.loads(other.read_bytes())
        if (variant["native"]["linkage"] != "static" or len(variant["links"]) != 1
                or any(data[k] != variant[k] for k in ("name", "version", "abiVersion", "dependencies"))):
            raise ValueError(f"{package} has an incompatible static variant")
        variants[other] = sha256(other)
        path = member(other.parent, variant["links"][0].removeprefix("./"))
        providers[package] = sha256(path)
        if (providers[package] != variant["native"]["sha256"]
                or inputs.get(path.resolve()) != providers[package]):
            raise ValueError(f"{package} did not link its installed archive")
    expected = {p.resolve(): value for p, value in {**manifests, **variants}.items()}
    if expected != {p: value for p, value in inputs.items() if p.name == "xlang.package.json"}:
        raise ValueError("unexpected package selection or manifest mismatch")
    return {p.parent.name: value for p, value in manifests.items()}, providers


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
        with TemporaryDirectory(dir=out, prefix="case-") as folder:
            work = Path(folder).resolve()
            case_env = dict(env, TMP=str(work), TEMP=str(work), TMPDIR=str(work))
            source = directory / (name + ".xl")
            image = work / ("example.exe" if os.name == "nt" else "example")
            report = work / "inputs.json"
            execute([xl, "check", source], work, case_env, "ok")
            jit = execute([xl, "run", source], work, case_env, expected)
            execute([xl, "build", source, "--input-report", report, "-o", image], work, case_env)

            data = json.loads(report.read_bytes())
            if not data["complete"] or data.get("XLANG_PACKAGE_PATH"):
                raise ValueError(f"{name}: expected complete SDK inputs without a package override")
            inputs = {Path(row["path"]).resolve(): row.get("sha256", "").lower() for row in data["files"]}
            manifests, archives = selected_packages(packages, dependencies, inputs)
            if inputs.get(source.resolve()) != sha256(source):
                raise ValueError(f"{name}: input mismatch for {source}")

            imports = binary_imports(image, work, case_env, execute)
            if not imports or {"xl.dll", "xlc.dll", "libxl.so", "libxlc.so"} & {k.lower() for k in imports}:
                raise ValueError(f"{name}: unexpected standalone imports {imports}")
            aot = execute([image], work, case_env, expected)
            results[name] = dict(jit=jit, aot=aot, imports=imports, sourceSha256=sha256(source),
                                 inputsSha256=sha256(report), imageSha256=sha256(image),
                                 manifests=manifests)
            if archives:
                results[name]["archives"] = archives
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
