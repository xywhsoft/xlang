"""Compile-only checks for factory access and private extension constructors."""

import argparse
import json
import os
from pathlib import Path
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[3]
NEGATIVES = {
    "blake2": {"private_adopt_constructor_negative": 4},
    "blake3": {"private_adopt_constructor_negative": 2},
    "csv": {"private_constructor": 1},
    "sha3": {"private_adopt_constructor_negative": 2},
    "sharedmem": {"private_constructor_negative": 1},
    "stb_image": {"private_adopt_constructor_negative": 1},
    "stb_truetype": {"private_bitmap_constructor_negative": 1, "private_font_constructor_negative": 1},
    "zip": {"private_memory_constructor_negative": 1},
}


def fixtures(directory):
    package = directory / "access_api"
    package.mkdir()
    manifest = dict(format="xlang-package-1", name="access_api", version="1.0.0", abiVersion="1",
                    artifact=dict(kind="source", cSources=[], xlSources=["types.xl", "factory.xl"]))
    (package / "xlang.package.json").write_text(json.dumps(manifest), encoding="utf-8")
    (package / "types.xl").write_text("""export class Number
    int number = 0
    private create(int n)
        self.number = n
    end
    create(string label)
        self.number = 3
    end
end
export class Hidden<T>
    T data
    private create(T data)
        self.data = data
    end
end
export class Auto
    private create()
    end
end
""", encoding="utf-8")
    (package / "factory.xl").write_text(
        "export func make() as Number\n    return Number(1)\nend\n", encoding="utf-8")
    cases = {
        "factory_and_public_overload": ('auto a = api.make()\nauto b = api.Number("text")', 0),
        "private_overload": ("auto a = api.Number(1)", 1),
        "generic": ("auto a = api.Hidden::<int>(2)", 1),
        "explicit_base": ("class Child extends api.Number\n    create()\n        base(5)\n    end\nend", 1),
        "implicit_base": ("class Child extends api.Auto\n    int n = 2\nend", 1),
        "implicit_base_in_create": ("class Child extends api.Auto\n    create()\n    end\nend", 1),
        "public_base": ('class Child extends api.Number\n    create()\n        base("ok")\n    end\nend', 0),
    }
    for name, (source, count) in cases.items():
        path = directory / (name + ".xl")
        path.write_text("import access_api as api\n" + source + "\n", encoding="utf-8")
        yield path, count


def verify(command, packages, directory, source_driver=None):
    env = dict(os.environ, XLANG_PACKAGE_PATH=os.pathsep.join(map(str, (directory, packages))))
    cases = list(fixtures(directory))
    for name, tests in NEGATIVES.items():
        cases.append((ROOT / "test/cases" / f"extlib_{name}.xl", 0))
        for stem, expected in tests.items():
            cases.append((packages / name / "test" / (stem + ".xl"), expected))
    failures = []
    for path, expected in cases:
        with tempfile.TemporaryDirectory(dir=directory, prefix="case-") as temp:
            env.update(TMPDIR=temp, TEMP=temp, TMP=temp)
            # The negative sources can contain invalid native handles. Never run them.
            result = subprocess.run([*command, path], cwd=ROOT, env=env, timeout=90, capture_output=True)
            text = (result.stderr + result.stdout).decode("utf-8", "replace")
            if (result.returncode != int(expected != 0)
                    or text.count("private class member is not accessible") != expected):
                failures.append(f"{path}: expected {expected} access errors, exit {result.returncode}\n{text[:900]}")
            if source_driver:
                # The public API reports only its first diagnostic. Keep the exact
                # per-call counts above and independently exercise typed IR emission.
                target = Path(temp) / "typed.json"
                probe = subprocess.run([source_driver, path, "ir-typed", target], cwd=ROOT,
                                       env=env, timeout=90, capture_output=True)
                output = (probe.stderr + probe.stdout).decode("utf-8", "replace")
                if expected:
                    valid = probe.returncode == 1 and "[sem] private class member is not accessible" in output
                else:
                    valid = probe.returncode == 0 and target.is_file() and target.stat().st_size > 0
                if not valid:
                    failures.append(f"{path}: unexpected source-driver result {probe.returncode}\n{output[:900]}")
    if failures:
        raise SystemExit("\n".join(failures))
    print(f"PASS {len(cases)} compile-only checks across {len(NEGATIVES)} installed packages and local fixtures")
    if source_driver:
        print(f"PASS {len(cases)} additional public source-driver checks")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    runtime = ROOT / ("release/win_x64" if os.name == "nt" else "release/linux_x64")
    parser.add_argument("--packages", type=Path, default=runtime / "extlibs")
    compiler = parser.add_mutually_exclusive_group()
    compiler.add_argument("--xl", type=Path, default=runtime / ("xl.exe" if os.name == "nt" else "xl"))
    compiler.add_argument("--frontend", type=Path, help="Compile-only frontend taking a single source path")
    parser.add_argument("--source-driver", type=Path, help="Also check typed IR via the public source driver")
    args = parser.parse_args()
    command = [args.frontend.resolve()] if args.frontend else [args.xl.resolve(), "check"]
    with tempfile.TemporaryDirectory(prefix="constructor-access-") as temp:
        verify(command, args.packages.resolve(), Path(temp),
               args.source_driver.resolve() if args.source_driver else None)


if __name__ == "__main__":
    main()
