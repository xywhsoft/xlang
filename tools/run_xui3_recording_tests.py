"""Exercise XUI's managed callbacks against a disposable recording host."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess


ROOT = Path(__file__).resolve().parents[1]
CASES = ROOT / "test/cases"


def text(path):
    return path.read_text(encoding="utf-8")


def tests(webview):
    for case in sorted(CASES.glob("foreign_xui_*.xl")):
        if not webview and case.stem.startswith("foreign_xui_webview"):
            continue
        if re.search(r"\b(cpuResources|fixture\w*Resources|messageRendererResources|fixtureRenderBackend)\b",
                     text(case)):
            yield case
    for suffix in ("package_native_sequence", "package_shape_factory", "clipboard_batch"):
        yield CASES / f"foreign_xge3_{suffix}.xl"


def sources(case):
    # xl already compiles the same-name C sidecar. Some fixtures include a
    # common implementation directly, others need a separate translation unit.
    if case.stem.startswith("foreign_xui_webview"):
        return [CASES / "foreign_xui_webview_native.c"]
    sidecar = case.with_suffix(".c")
    extra = set()
    for stem in set(re.findall(r'test/cases/(foreign_\w+)\.h', text(case))):
        for suffix in (".c", "_native.c"):
            path = CASES / (stem + suffix)
            if path.is_file():
                extra.add(path)
                break
    included = set()
    pending = list(extra | ({sidecar} if sidecar.is_file() else set()))
    while pending:
        owner = pending.pop()
        for name in re.findall(r'#include\s+"(?:test/cases/)?(foreign_\w+\.c)"', text(owner)):
            path = CASES / name
            if path not in included:
                included.add(path)
                pending.append(path)
    return sorted(extra - included - {sidecar})


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ("compiler", "packages", "native-root", "out"):
        parser.add_argument("--" + key, type=Path, required=True)
    parser.add_argument("--jobs", type=int, default=3)
    parser.add_argument("--webview", action="store_true", help="Also require WebView-enabled XGE and bindings")
    args = parser.parse_args()
    packages, native, out = args.packages.resolve(), args.native_root.resolve(), args.out.resolve()
    marker = json.loads(text(packages / "xui-test-only.json"))
    binary = packages / "_xge_native/native" / ("xge3_host.dll" if os.name == "nt" else "libxge3_host.so")
    if not marker.get("testOnly") or marker["instrumented"] != hashlib.sha256(binary.read_bytes()).hexdigest():
        parser.error("Expected a matching disposable recording host from prepare_xui_recording.py")
    env = dict(os.environ, XLANG_PACKAGE_PATH=str(packages), XL6_SOURCE_NATIVE_ROOT=str(ROOT),
               XUI_TEST_IMAGE=str(native / "examples/xui/xui_image/assets/file.png"))
    env.pop("XLANG_TEST_PRIVATE_CLIPBOARD", None)
    out.mkdir(parents=True, exist_ok=False)

    def run(case):
        cmd = [args.compiler.resolve(), "run", case, *sources(case),
               "--inc-path", ROOT, "--inc-path", native, "--inc-path", native / "src/xui/core"]
        with (out / (case.stem + ".log")).open("wb") as log:
            try:
                result = subprocess.run(cmd, cwd=ROOT, env=env, stdout=log, stderr=subprocess.STDOUT,
                                        timeout=120, creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
                code = result.returncode
            except subprocess.TimeoutExpired:
                log.write(b"\ntimeout\n")
                code = -1
        return {"case": case.stem, "status": code}

    cases = list(tests(args.webview))
    failures = 0
    with ThreadPoolExecutor(args.jobs) as workers, (out / "results.jsonl").open("w", encoding="utf-8") as report:
        for row in workers.map(run, cases):
            print(json.dumps(row), file=report, flush=True)
            if row["status"]:
                failures += 1
                print(f"{row['case']} failed ({row['status']})")
    print(f"XUI recording tests passed {len(cases) - failures}/{len(cases)}")
    return int(failures > 0)


if __name__ == "__main__":
    raise SystemExit(main())
