"""Exercise independent syntax trees and a diamond of multi-file package imports."""
import argparse
import json
import os
from pathlib import Path
import subprocess


def check_trees(root, runtime, out):
    sources = [
        "test/parse_cache_test.c", "src/lexer/xl6_lexer_api.c", "src/diag/xl6_diag.c",
        "src/ast/xl6_ast.c", "src/common/xl6_output.c", "src/common/xl6_console.c",
        "src/sem/xl6_completion.c", "src/parser/xl6_parser.c", "src/parser/xl6_parser_api.c",
        "src/lexer/xl6_lexer_gen.c", "src/lexer/xl6_token.c",
    ]
    windows = os.name == "nt"
    library = runtime / ("xl.dll" if windows else "libxl.so")
    program = out / ("parse-cache.exe" if windows else "parse-cache")
    subprocess.run(["gcc", "-std=c11", "-O2", "-I.", "-I" + str(runtime),
                    "-I" + str(runtime / "include"), *sources, library, "-o", program],
                   cwd=root, check=True, timeout=240)
    files = []
    for name in ("xui", "xge", "_xge_native"):
        package = runtime / "extlibs" / name
        manifest = package / "xlang.package.json"
        if manifest.is_file():
            sources = json.loads(manifest.read_bytes())["artifact"]["xlSources"]
            files.extend(package / path for path in sources)
    env = os.environ.copy()
    key = "PATH" if windows else "LD_LIBRARY_PATH"
    env[key] = os.pathsep.join([str(runtime), env.get(key, "")])
    subprocess.run([program, *files], env=env, cwd=out, check=True, timeout=120)


def check_imports(xl, out):
    package = out / "parse_probe"
    package.mkdir()
    manifest = dict(format="xlang-package-1", name=package.name, version="1.0.0", abiVersion="1",
                    artifact=dict(kind="source", xlSources=["types.xl", "first.xl", "second.xl"], cSources=[]),
                    links=[], loadlibs=[], dependencies=[], native=dict(singleton=False))
    (package / "xlang.package.json").write_text(json.dumps(manifest), encoding="utf-8")
    padding = "// large declaration file\n" * 200
    (package / "types.xl").write_text(
        'export typedef Count = int\nexport class Box\n int value = 21\nend\n'
        'export extern "abs" func nativeAbs(c_int value) as c_int\n' + padding,
        encoding="utf-8")
    (package / "first.xl").write_text(
        'int loads = 0\nloads += 1\nprintln("first")\n'
        'func hidden() as int\n return 20\nend\n' + padding, encoding="utf-8")
    (package / "second.xl").write_text(
        'println("second")\nexport func answer() as int\n return hidden() + loads\nend\n'
        + padding, encoding="utf-8")
    branch = out / "branch.xl"
    branch.write_text("import parse_probe as right\nexport func viaBranch() as int\n"
                      " right.Box box = right.Box()\n return box.value\nend\n", encoding="utf-8")
    main = out / "probe.xl"
    imports = 'import parse_probe as left\nfrom "./branch.xl" import viaBranch\n'
    main.write_text(imports + 'left.Count n = left.answer()\nassert n + viaBranch() == 42\nprintln("ok")\n',
                    encoding="utf-8")
    env = dict(os.environ, XLANG_PACKAGE_PATH=str(out))
    exe = out / ("probe.exe" if os.name == "nt" else "probe")
    expected = ["first", "second", "ok"]
    for cmd, output in (([xl, "run", main], expected),
                        ([xl, "build", main, "-o", exe], None), ([exe], expected)):
        result = subprocess.run(cmd, env=env, cwd=out, capture_output=True, timeout=120)
        if result.returncode or (output and result.stdout.decode("utf-8-sig").splitlines() != output):
            raise RuntimeError((cmd, result.returncode, result.stdout, result.stderr))
    # The middle module has no prior declarations. Its child must restore the
    # original definitions even though the entry already imported the package.
    (out / "middle.xl").write_text('from "./branch.xl" import viaBranch\n'
                                   'export func relay() as int\n return viaBranch()\nend\n',
                                   encoding="utf-8")
    # Repeated public names share an index chain but keep separate namespaces.
    (out / "other.xl").write_text('export func answer() as int\n return 77\nend\n', encoding="utf-8")
    main.write_text('import parse_probe as left\nfrom "./middle.xl" import relay\n'
                    'import "./other.xl" as right\nassert right.answer() == 77\n'
                    'assert relay() == left.answer()\nprintln("ok")\n', encoding="utf-8")
    result = subprocess.run([xl, "run", main], env=env, cwd=out, capture_output=True, timeout=120)
    if result.returncode or result.stdout.decode("utf-8-sig").splitlines() != expected:
        raise RuntimeError((result.returncode, result.stdout, result.stderr))
    main.write_text(imports + "left.hidden()\n", encoding="utf-8")
    result = subprocess.run([xl, "check", main], env=env, cwd=out, capture_output=True, timeout=120)
    error = result.stdout + result.stderr
    if not result.returncode or b"no such exported symbol" not in error or b"probe.xl:3:" not in error:
        raise RuntimeError(error)
    print("Package aliases, visibility, diagnostic location and initialization order passed.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True, help="New scratch directory")
    args = parser.parse_args()
    xl, out = args.xl.resolve(), args.out.resolve()
    out.mkdir(parents=True)
    check_imports(xl, out)
    check_trees(Path(__file__).resolve().parents[1], xl.parent, out)
