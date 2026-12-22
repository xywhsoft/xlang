"""Exercise the checked package constants in xlang JIT and standalone programs."""

import json
import os
from pathlib import Path

from check_xjwt import run
from check_xrt_package_inputs import digest, member, read


def program(package, matches):
    # Limit the number of assertions per frame even in unoptimized JIT code.
    lines = [f'import "{package}" as api', ""]
    calls = []
    checks = []
    for names in matches.values():
        for key, entry in names.items():
            kind, value = entry["type"], entry["value"]
            if kind == "string":
                expected = json.dumps(value)
            elif kind == "c_size" and value > (1 << 63) - 1:
                expected = f"c_size(uint64({value}))"
            else:
                expected = f"{kind}({value})"
            checks.append(f'    assert api.{key} == {expected}, "{key}"')
    if not checks:
        raise ValueError(f"no constants to exercise for {package}")
    for i in range(0, len(checks), 48):
        call = f"part{i // 48}()"
        lines.extend([f"func {call}", *checks[i:i+48], "end", ""])
        calls.append("    " + call)
    marker = f"{package} {len(checks)}"
    lines.extend(["func main(...) as int", *calls, f'    println("{marker}")', "    return 0", "end", ""])
    return "\n".join(lines), marker


def exercise(xl, package, out, matches, timeout):
    out.mkdir()
    work = out.resolve()
    env = dict(os.environ)
    for key in ("XLANG_PACKAGE_PATH", "XLANG_SDK_ROOT"):
        env.pop(key, None)
    code, expected = program(package.name, matches)
    source = work / "constants.xl"
    source.write_text(code, encoding="utf8", newline="\n")
    image = work / ("constants.exe" if os.name == "nt" else "constants")
    inputs = work / "inputs.json"
    jit = run([xl, "run", source], work, env, expected, timeout=timeout)
    run([xl, "build", source, "--input-report", inputs, "-o", image], work, env, timeout=timeout)
    report = read(inputs)
    recorded = {Path(row["path"]).resolve(): row.get("sha256", "").lower() for row in report["files"]}
    required = {source, package / "xlang.package.json"}
    required.update(member(package, info["path"]) for names in matches.values() for info in names.values())
    if (not report["complete"] or report.get("XLANG_PACKAGE_PATH")
            or any(recorded.get(path.resolve()) != digest(path) for path in required)):
        raise ValueError(f"missing or changed constant inputs for {package.name}")
    aot = run([image], work, env, expected, timeout=timeout)
    return dict(jit=jit, standalone=aot, imageSha256=digest(image), inputsSha256=digest(inputs),
                programSha256=digest(source), assertions=sum(len(v) for v in matches.values()))
