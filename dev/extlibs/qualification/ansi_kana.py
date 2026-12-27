"""Check canonical Japanese kana and spacing marks through both XLang execution paths."""
from pathlib import Path
import argparse
import os
import subprocess
import tempfile
import unicodedata

ROOT = Path(__file__).resolve().parents[3]


def spellings():
    for code in range(0x3000, 0x3100):
        composed = chr(code)
        parts = unicodedata.normalize("NFD", composed)
        if len(parts) == 2 and parts[1] in "\u3099\u309a":
            if unicodedata.normalize("NFC", parts) == composed:
                yield composed, parts


def main():
    platform = "win_x64" if os.name == "nt" else "linux_x64"
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--release", type=Path, default=ROOT / "release" / platform)
    parser.add_argument("--packages", type=Path)
    args = parser.parse_args()
    release = args.release.resolve()
    packages = args.packages.resolve() if args.packages else release / "extlibs"
    compiler = release / ("xl.exe" if os.name == "nt" else "xl")
    pairs = list(spellings())
    if not pairs or {b[1] for _, b in pairs} != set("\u3099\u309a"):
        raise RuntimeError("expected both combining marks in the Unicode dataset")
    cases = [(s, 2) for pair in pairs for s in pair] + [("ハ\u309b", 4), ("ハ\u309c", 4)]
    code = '''import ansi
func reportWidth(string value)
    string styled = ansi.bold(value)
    assert ansi.strip(styled) == value
    println(ansi.displayWidth(value))
    println(ansi.displayWidth(styled))
end
'''
    code += "".join(f'reportWidth("{s}")\n' for s, _ in cases)
    expected = [n for _, width in cases for n in (width, width)]
    print(f"Unicode {unicodedata.unidata_version}, {len(pairs)} pairs, {len(expected)} widths per path")
    with tempfile.TemporaryDirectory(prefix="ansi-kana-") as directory:
        base = Path(directory)
        source = base / "kana.xl"
        source.write_text(code, encoding="utf-8")
        exe = base / ("kana.exe" if os.name == "nt" else "kana")
        env = dict(os.environ, XLANG_PACKAGE_PATH=str(packages))
        for key in ("PATH", "LD_LIBRARY_PATH"):
            env[key] = os.pathsep.join(filter(None, (str(release), env.get(key))))

        def run(*args):
            return subprocess.check_output(args, cwd=base, env=env, timeout=600)

        run(compiler, "check", source)
        jit = run(compiler, "run", source)
        run(compiler, "build", source, "-o", exe)
        failures = 0
        for name, data in (("jit", jit), ("executable", run(exe))):
            actual = [int(s) for s in data.splitlines()]
            if len(actual) != len(expected):
                raise RuntimeError(f"{name} returned {len(actual)} widths instead of {len(expected)}")
            bad = [i for i, n in enumerate(expected) if actual[i] != n]
            print(f"{name}: {len(bad)} mismatches")
            for i in bad[:3]:
                print(f"  {cases[i // 2][0]!a} styled={bool(i % 2)} expected {expected[i]} got {actual[i]}")
            failures += len(bad)
    return int(failures != 0)


if __name__ == "__main__":
    raise SystemExit(main())
