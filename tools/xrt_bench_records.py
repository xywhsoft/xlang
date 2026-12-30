"""Keep only the measurements and build receipts from standalone XRT benchmarks."""

import json
from pathlib import Path
from tempfile import TemporaryDirectory

from check_xjwt import sha256


def run_standalone(runner, xl, out, *args, **kwargs):
    """Run in a private sibling directory so even a failed compile leaves no image."""
    if out.exists() or out.is_symlink():
        raise FileExistsError(f"benchmark output already exists: {out}")
    out.parent.mkdir(exist_ok=True, parents=True)
    with TemporaryDirectory(dir=out.parent, prefix="bench-") as tmp:
        work = Path(tmp).resolve() / "program"
        result = runner(xl, work, *args, **kwargs)
        if result is None:
            # MQTT store and worker write their own report with per-mode keys.
            summary = work / "bench.json"
            inputs = work / "inputs.json"
            result = json.loads(summary.read_bytes())
            if "staticAot" in result:
                modes = ["staticAot"] + (["dynamicJit"] if "dynamicJit" in result else [])
            else:
                modes = ["aotStatic", "jitDynamic"]
                if not all(mode in result for mode in modes):
                    raise ValueError("missing worker measurements")
        else:
            summary = work / "summary.json"
            inputs = work / "aot-input.json"
            summary.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
            modes = [f"{execution}-{first}-first" for execution in ("aot", "jit") for first in ("c", "xlang")]
            if set(modes) != set(result["runs"]):
                raise ValueError("missing benchmark measurements")
        artifact = json.loads(inputs.read_bytes())["artifact"]
        image = Path(artifact["path"])
        if (image.is_symlink() or image.resolve().parent != work
                or sha256(image) != artifact["sha256"].lower()
                or sha256(image) != result.get("aotSha256", result.get("aotBinarySha256"))
                or sha256(inputs) != result.get("aotInputReportSha256", result.get("aotBuildReportSha256"))):
            raise ValueError("benchmark image or inputs do not match the summary")
        records = [summary, inputs, *(work / f"{mode}.log" for mode in modes)]
        if any(p.is_symlink() or not p.is_file() or not p.stat().st_size for p in records):
            raise ValueError("missing benchmark record")
        out.mkdir()
        for record in records:
            record.rename(out / record.name)
        print(out.resolve() / summary.name)
