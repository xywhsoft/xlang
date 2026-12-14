"""Verify xlang's static library output and mixed GCC binary dependencies."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    xl = args.xl.resolve(strict=True)
    out = args.out.resolve()
    out.mkdir(parents=True)
    package = out / "package"
    native = package / "native"
    native.mkdir(parents=True)
    gcc_package = out / "gcc_fixture"
    gcc_package.mkdir()
    env = dict(os.environ, XLANG_PACKAGE_PATH=str(out))
    rows = []
    report = {"compiler": str(xl), "compilerSha256": hashlib.sha256(xl.read_bytes()).hexdigest(),
              "passed": False, "checks": rows}

    def write(path, body):
        path.write_text(body, encoding="utf-8")
        return path

    def run(label, cmd, diagnostic=None, optional=False):
        command = [str(part) for part in cmd]
        try:
            result = subprocess.run(command, cwd=out, env=env, capture_output=True, text=True,
                                    errors="replace", timeout=60 if diagnostic else 150)
        except subprocess.TimeoutExpired:
            rows.append({"name": label, "command": command, "timeout": True})
            raise
        output = result.stdout + result.stderr
        rows.append({"name": label, "command": command, "exit": result.returncode, "output": output})
        if not optional:
            assert (result.returncode == 0 if diagnostic is None
                    else result.returncode != 0 and diagnostic in output), (label, output)
        return result

    try:
        run("compiler-version", [xl, "--version", "--json"])
        run("gcc-version", ["gcc", "-dumpfullversion"])
        producer = write(out / "producer.xl", """\
extern "gcc_object_add" @no_raise func objectAdd(c_int value) as c_int
extern "gcc_archive_mul" @no_raise func archiveMul(c_int value) as c_int
export "xlang_archive_value" func value(c_int input) as c_int
    return archiveMul(objectAdd(input))
end
""")
        other = write(out / "other.xl", """\
extern "tcc_fixture_value" @no_raise func helperValue() as c_int
export "xlang_other_archive_value" func otherValue() as c_int
    return helperValue()
end
""")
        tcc_helper = write(out / "tcc_helper.c", "int tcc_fixture_value(void) { return 3; }\n")
        helper = write(out / "helper.c",
                       "extern int xlang_other_archive_value(void);\n"
                       "int gcc_object_add(int value) { return value + 4 + xlang_other_archive_value(); }\n")
        provider = write(out / "provider.c", "int gcc_archive_mul(int value) { return value * 3; }\n")
        obj, member = gcc_package / "object.o", out / "member.o"
        gcc_archive, archive = gcc_package / "libgcc_fixture.a", native / "libxlang_fixture.a"
        other_archive = native / "libxlang_other.a"
        header = native / "producer.h"
        flags = ["gcc", "-O2", "-fno-lto", "-ffunction-sections", "-fdata-sections", "-c"]
        run("gcc-object", [*flags, helper, "-o", obj])
        run("gcc-archive-member", [*flags, provider, "-o", member])
        run("gcc-archive", ["ar", "rcs", gcc_archive, member])
        run("static-xlang", [xl, "build", producer, "--static", "-o", archive,
                             "--emit-header", header])
        run("second-static-xlang", [xl, "build", other, tcc_helper, "--static", "-o", other_archive])
        assert archive.read_bytes().startswith(b"!<arch>\n")
        assert b"xl_script_" not in header.read_bytes()
        run("read-archive-with-ar", ["ar", "t", archive])
        receipt = out / "inputs.json"
        run("static-input-receipt", [xl, "build", producer, "--static", "-o", archive,
                                     "--input-report", receipt])
        assert json.loads(receipt.read_text(encoding="utf-8"))["complete"]
        sources = out / "producer-sources"
        sources.mkdir()
        for source in (producer, other, helper, provider, tcc_helper):
            source.rename(sources / source.name)
        provider = sources / provider.name

        write(package / "api.xl", """\
export extern "xlang_archive_value" @header("producer.h") func value(c_int input) as c_int
export extern "xlang_other_archive_value" func otherValue() as c_int
""")
        manifest = {
            "format": "xlang-package-1", "name": "package", "version": "1.0.0", "abiVersion": "1",
            "artifact": {
                "kind": "source", "xlSources": ["api.xl"], "includeDirs": ["native"],
                "runtimeSymbols": ["xl6CodeLeaseAcquireScoped", "xl6ForeignCallBegin"],
            },
            "links": ["native/libxlang_fixture.a", "native/libxlang_other.a"],
            "dependencies": [{"name": "gcc_fixture", "version": "1.0.0", "abiVersion": "1"}],
        }
        write(package / "xlang.package.json", json.dumps(manifest))
        write(gcc_package / "api.xl",
              'export extern "gcc_archive_mul" @no_raise func mul(c_int value) as c_int\n')
        write(gcc_package / "xlang.package.json", json.dumps({
            "format": "xlang-package-1", "name": "gcc_fixture",
            "version": "1.0.0", "abiVersion": "1",
            "artifact": {"kind": "source", "xlSources": ["api.xl"]},
            "links": ["./object.o", "./libgcc_fixture.a"],
        }))
        consumer = write(out / "consumer.xl", """\
import "./package"
func main(...) as int
    if package.value(c_int(6)) != c_int(39) or package.otherValue() != c_int(3)
        return 1
    end
    return 0
end
""")
        run("mixed-package-jit", [xl, "run", consumer])
        image = out / ("consumer.exe" if os.name == "nt" else "consumer")
        run("mixed-package-aot", [xl, "build", consumer, "-o", image])
        run("mixed-package-aot-execution", [image])

        before = archive.read_bytes()
        bad_producer = write(out / "main.xl", "func main(...) as int\n    return 0\nend\n")
        run("reject-entry", [xl, "build", bad_producer, "--static", "-o", archive], "xlang main")
        assert archive.read_bytes() == before
        global_state = write(out / "global.xl", """\
int state = 1
export "xlang_global" func value() as int
    return state
end
""")
        run("reject-language-global", [xl, "build", global_state, "--static", "-o", archive],
            "global storage")
        assert archive.read_bytes() == before

        direct = write(out / "direct.xl", """\
extern "gcc_archive_mul" @no_raise func mul(c_int value) as c_int
func main(...) as int
    if mul(c_int(2)) != c_int(6)
        return 1
    end
    return 0
end
""")
        thin = out / "thin.a"
        run("gcc-thin", ["ar", "rcsT", thin, member])
        run("reject-thin", [xl, "run", direct, "--link", thin], "thin archive")
        slim = out / "slim.o"
        lto = run("gcc-lto", ["gcc", "-O2", "-flto", "-fno-fat-lto-objects",
                              "-c", provider, "-o", slim], optional=os.name == "nt")
        if lto.returncode == 0:
            slim_archive = out / "slim.a"
            run("gcc-lto-archive", ["gcc-ar", "rcs", slim_archive, slim])
            run("reject-slim-object", [xl, "run", direct, "--link", slim], "GCC LTO-only")
            run("reject-slim-archive", [xl, "run", direct, "--link", slim_archive], "GCC LTO-only")
            fat = out / "fat.o"
            fat_archive = out / "fat.a"
            run("gcc-fat-lto", ["gcc", "-O2", "-flto", "-ffat-lto-objects",
                                "-c", provider, "-o", fat])
            run("gcc-fat-archive", ["gcc-ar", "rcs", fat_archive, fat])
            run("fat-native-code", [xl, "run", direct, "--link", fat_archive])
        else:
            report["ltoSkipped"] = lto.stderr
        report["passed"] = True
    finally:
        write(out / "report.json", json.dumps(report, indent=2) + "\n")


if __name__ == "__main__":
    main()
