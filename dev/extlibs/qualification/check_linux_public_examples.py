"""用已安装的 Linux 运行时验证公开双语范例，无需设置包搜索路径。"""

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile


# 元组为 XL、C；相对路径以包的 examples 或发布目录的 examples 开头。
EXAMPLES = {
    "argon2": ("phc_policy.xl", "phc_policy_c.c"),
    "barcode": ("examples/extlibs/graphics/barcode.xl", "barcode.c"),
    "color": ("theme.xl", "theme_c.c"),
    "css": ("audit.xl", "audit_c.c"),
    "gettext": ("layout.xl", "layout_c.c"),
    "md4c": ("article.xl", "article_c.c"),
    "semver": ("ranges.xl", "ranges_c.c"),
    "sysinfo": ("metrics.xl", "metrics_c.c"),
    "procps": ("examples/extlibs/system/procps.xl", "procps_c.c"),
    "crontab": ("examples/extlibs/system/crontab.xl", "crontab.c"),
    "floatEnv": ("examples/extlibs/system/floatEnv.xl", "float_env_c.c"),
    "fuzzy": ("examples/extlibs/data_format/fuzzy.xl", "fuzzy_c.c"),
    "geohash": ("dateline.xl", "dateline_c.c"),
    "langdetect": ("review_queue.xl", "review_queue_c.c"),
    "pinyin": ("search_keys.xl", "search_keys_c.c"),
    "plist": ("portable_state.xl", "portable_state_c.c"),
    "qr": ("examples/extlibs/graphics/qr.xl", "examples/extlibs/graphics/qr_c.c"),
    "slugify": ("examples/extlibs/data_format/slugify.xl", "slugify_c.c"),
    "totp": ("examples/extlibs/crypto/totp.xl", "totp_c.c"),
    "units": ("examples/extlibs/data_format/units.xl", "units_c.c"),
}


def sha256(path):
    with path.open("rb") as file:
        return hashlib.file_digest(file, "sha256").hexdigest()


def run(args, root, env, seconds=60):
    command = [str(part) for part in args]
    try:
        result = subprocess.run(command, cwd=root, env=env, text=True, encoding="utf-8",
                                errors="replace", capture_output=True, timeout=seconds)
        return {"command": command, "exit": result.returncode, "stdout": result.stdout, "stderr": result.stderr}
    except (OSError, subprocess.TimeoutExpired) as error:
        return {"command": command, "exit": None, "stdout": "", "stderr": str(error)}


def c_sources(package, example, root):
    artifact = json.loads((package / "xlang.package.json").read_text(encoding="utf-8-sig"))["artifact"]
    includes = re.findall(r'^\s*#\s*include\s*"([^"\n]+\.c)"',
                          example.read_text(encoding="utf-8-sig"), flags=re.M)
    embedded = {(example.parent / filename).resolve() for filename in includes}
    sources = [(package / source).relative_to(root) for source in artifact["cSources"]
               if (package / source).resolve() not in embedded]
    flags = [item for path in artifact.get("includeDirs", []) for item in ("--inc-path", package / path)]
    return [*sources, *flags]


def validate_outputs(name, output):
    if not all(output):
        return False
    if name != "sysinfo":
        return all(text == output[0] for text in output)
    # 瞬时系统值允许变化，检查每个程序自报的三个指标及范围。
    pattern = r"available:\s*(\d+)\s+usage:\s*(\d+)\s+uptime:\s*(\d+)\s*"
    for text in output:
        match = re.fullmatch(pattern, text)
        if match is None or not 0 <= int(match[2]) <= 100:
            return False
    return True


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--release", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--work-root", type=Path, help="临时构建目录的父目录，每个范例结束后清理")
    parser.add_argument("--timeout", type=int, help="覆盖单个进程的超时秒数，供软件模拟环境使用")
    parser.add_argument("--package", action="append", choices=EXAMPLES)
    args = parser.parse_args()
    if args.timeout is not None and args.timeout <= 0:
        parser.error("--timeout must be positive")
    root = args.release.resolve()
    xl = root / "xl"
    env = dict(os.environ, LC_ALL="C.UTF-8", TZ="UTC")
    env.pop("XLANG_PACKAGE_PATH", None)
    before = {name: sha256(root / name) for name in ("xl", "libxl.so", "libxlc.so")}
    packages = {}
    for name in args.package or EXAMPLES:
        package = root / "extlibs" / name
        arguments = [package / "test/po_layout.po"] if name == "gettext" else []
        cases = []
        for lang, item in zip(("xl", "c"), EXAMPLES[name]):
            example = root / item if item.startswith("examples/") else package / "examples" / item
            launch = [example.relative_to(root)]
            # plist 的纯 C 范例直接包含整个所需 XML/二进制实现，不使用语言桥。
            if lang == "c" and name != "plist":
                launch.extend(c_sources(package, example, root))
            with tempfile.TemporaryDirectory(prefix="xlang-linux-installed-", dir=args.work_root) as temp:
                work = Path(temp).resolve()
                env.update(TMPDIR=str(work), TEMP=str(work), TMP=str(work))
                target = work / f"{name}-{lang}"
                jit = run([xl, "run", *launch, *(["--", *arguments] if arguments else [])],
                          root, env, args.timeout or 60)
                build = run([xl, "build", *launch, "-o", target], root, env, args.timeout or 120)
                aot = run([target, *arguments], root, env, args.timeout or 60) if build["exit"] == 0 else None
                cases.append({"language": lang, "exampleSha256": sha256(example), "jit": jit, "build": build, "aot": aot})
        processes = [case[phase] for case in cases for phase in ("jit", "build", "aot")]
        stdout = [case[phase]["stdout"] for case in cases for phase in ("jit", "aot") if case[phase]]
        passed = all(process and process["exit"] == 0 for process in processes) and validate_outputs(name, stdout)
        packages[name] = {"passed": passed, "cases": cases}
        print(f"{name}: {'PASS' if passed else 'FAIL'}", flush=True)
    after = {name: sha256(root / name) for name in before}
    result = {"runtime": str(root), "artifacts": None, "runtimeSha256": before,
              "runtimeUnchanged": before == after, "packages": packages}
    args.output.write_text(json.dumps(result, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    return int(before != after or not all(row["passed"] for row in packages.values()))


if __name__ == "__main__":
    raise SystemExit(main())
