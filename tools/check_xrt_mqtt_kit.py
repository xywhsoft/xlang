"""Check the installed MQTT examples and forward loopback messages over TCP, TLS and WebSocket."""

import argparse
from functools import partial
import json
import os
from pathlib import Path
import shutil
import subprocess
from tempfile import TemporaryDirectory

from check_xjwt import binary_imports, run, sha256
from check_xrt_package_inputs import member


CASES = {
    "forward_a_local_mqtt_message": "forwarded sensors/room 21",
    "forward_a_local_mqtt_message_over_tls": "forwarded sensors/room 21 over verified TLS",
    "forward_a_local_mqtt_message_over_websocket": "forwarded sensors/tea 21 from WS to verified WSS",
}


def providers(package):
    from stage_xmqtt_native import check_native_header

    check_native_header(package)
    manifest = member(package, "xlang.package.json")
    data = json.loads(manifest.read_bytes())
    native = data["native"]
    if (native["linkage"] != "dynamic" or not native["singleton"] or data["links"] != data["loadlibs"]
            or len(data["links"]) != 1):
        raise ValueError("expected a native MQTT package with a shared provider")
    shared = member(package, data["links"][0])
    other = member(package, native["variants"]["static"])
    variant = json.loads(other.read_bytes())
    if variant["native"]["linkage"] != "static" or len(variant["links"]) != 1:
        raise ValueError("expected the matching MQTT archive")
    static = member(other.parent, variant["links"][0].removeprefix("./"))
    if (shared.name != native["loadName"] or sha256(shared) != native["sha256"]
            or sha256(static) != variant["native"]["sha256"]):
        raise ValueError("MQTT native provider mismatch")
    return shared, static


def isolated(env, folder):
    return dict(env, TEMP=str(folder), TMP=str(folder), TMPDIR=str(folder))


def check(xl, out, timeout):
    package = xl.parent / "extlibs/xmqtt"
    shared, static = providers(package)
    env = dict(os.environ)
    for key in ("XLANG_PACKAGE_PATH", "XLANG_SDK_ROOT"):
        env.pop(key, None)
    out.mkdir(parents=True, exist_ok=False)
    invoke = partial(run, timeout=timeout)
    sources = package / "examples"
    checked = {}
    for src in sorted(sources.rglob("*.xl")):
        with TemporaryDirectory(dir=out, prefix="check-") as scratch:
            invoke([xl, "check", src], Path(scratch), isolated(env, scratch), "ok")
        checked[src.relative_to(sources).as_posix()] = sha256(src)
    print(f"Checked {len(checked)} MQTT source files", flush=True)
    results = {}
    for name, expected in CASES.items():
        src = member(sources, name + ".xl")
        with TemporaryDirectory(dir=out, prefix="jit-") as scratch:
            row = {"jit": invoke([xl, "run", src], Path(scratch), isolated(env, scratch), expected)}
        print(name, "JIT passed", flush=True)
        for mode in ("auto", "static", "dynamic"):
            with TemporaryDirectory(dir=out, prefix=mode + "-") as scratch:
                folder = Path(scratch)
                active = isolated(env, folder)
                image = folder / ("example.exe" if os.name == "nt" else "example")
                inputs = folder / "inputs.json"
                invoke([xl, "build", src, "--native-linkage", mode, "--input-report", inputs, "-o", image],
                       folder, active)
                data = json.loads(inputs.read_bytes())
                paths = {Path(f["path"]).resolve(): f["sha256"].lower() for f in data["files"]}
                provider = shared if mode == "dynamic" else static
                if (not data["complete"] or data.get("XLANG_PACKAGE_PATH") or paths.get(src) != checked[src.name]
                        or paths.get(provider) != sha256(provider)):
                    raise ValueError(f"{name} {mode} did not use the selected MQTT provider and lesson")
                imports = {lib.lower() for lib in binary_imports(image, folder, active, invoke)}
                if ({"xl.dll", "xlc.dll", "libxl.so", "libxlc.so"} & imports
                        or (shared.name.lower() in imports) != (mode == "dynamic")):
                    raise ValueError(f"{name} {mode} unexpected imports: {sorted(imports)}")
                if mode == "dynamic":
                    shutil.copy2(shared, folder / shared.name)
                    if os.name != "nt":
                        active["LD_LIBRARY_PATH"] = str(folder)
                output = invoke([image], folder, active, expected)
                row[mode] = dict(stdout=output, provider=sha256(provider), inputs=sha256(inputs), image=sha256(image))
                print(name, mode, "passed", flush=True)
        results[name] = row
    report = dict(compiler=sha256(xl), sources=checked, cases=results, shared=sha256(shared), static=sha256(static))
    (out / "report.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf8")
    return report


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--timeout", type=int, default=240)
    args = parser.parse_args()
    if args.timeout < 1:
        parser.error("--timeout must be positive")
    try:
        check(args.xl.resolve(), args.out.resolve(), args.timeout)
    except (KeyError, ValueError, RuntimeError, OSError, subprocess.SubprocessError) as error:
        parser.exit(1, f"MQTT kit check failed: {error}\n")
