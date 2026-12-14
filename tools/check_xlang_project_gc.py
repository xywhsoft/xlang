"""Check static-library section splitting and final GC of mixed native inputs."""

import argparse
import ctypes
import hashlib
import json
import os
from pathlib import Path
import subprocess


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", required=True, type=Path)
    parser.add_argument("--out", required=True, type=Path)
    args = parser.parse_args()
    xl = args.xl.resolve(strict=True)
    out = args.out.resolve()
    out.mkdir(parents=True)
    pkg = out / "package"
    pkg.mkdir()
    report = {
        "passed": False,
        "compiler": str(xl),
        "compilerSha256": hashlib.sha256(xl.read_bytes()).hexdigest(),
        "commands": [],
        "checks": [],
    }

    def write(path, contents):
        path.write_text(contents, encoding="utf-8")
        return path

    def require(label, condition):
        report["checks"].append({"name": label, "passed": bool(condition)})
        if not condition:
            raise AssertionError(label)

    def run(label, *args, diagnostic=None, cwd=out):
        command = list(map(str, args))
        try:
            r = subprocess.run(command, cwd=cwd, capture_output=True, text=True,
                               errors="replace", timeout=120 if diagnostic is None else 30)
        except subprocess.TimeoutExpired:
            report["commands"].append({"name": label, "command": command, "timeout": True})
            raise
        output = r.stdout + r.stderr
        report["commands"].append({"name": label, "command": command,
                                   "exit": r.returncode, "output": output})
        require(label, r.returncode == 0 if diagnostic is None
                else r.returncode != 0 and diagnostic in output)
        return r

    def executable(name):
        return out / (name + (".exe" if os.name == "nt" else ""))

    def link_app(label, entry, *options):
        image = executable(label)
        run(label + " link", xl, "build", entry, *options, "-o", image)
        run(label + " run", image)
        return image.read_bytes()

    try:
        run("GCC version", "gcc", "-dumpfullversion")
        producer = write(out / "producer.xl", """\
extern "xl_dead_helper" @no_raise func readDead(c_int n) as c_int
export "xl_archive_live" func live(c_int n) as c_int
    return n + c_int(3)
end
export "xl_archive_dead" func unused(c_int n) as c_int
    return readDead(n)
end
""")
        helper = write(out / "archive_helper.c", """\
char gc_archive_payload[] = "XLANG_PROJECT_GC_STATIC_PAYLOAD_820711";
int xl_dead_helper(int n) { return gc_archive_payload[n]; }
""")
        xlang_library = pkg / "producer.a"
        run("default archive build", xl, "build", producer, helper, "--static",
            "-o", xlang_library)
        original = xlang_library.read_bytes()
        for section in (b".text.xl_archive_live", b".text.xl_archive_dead",
                        b".text.xl_dead_helper", b".data.gc_archive_payload"):
            require("separate section " + section.decode(), section + b"." in original)
        run("GC requires final link", xl, "build", producer, helper, "--static",
            "--gc-sections", "-o", xlang_library, diagnostic="section GC requires a final link")
        require("failed build preserves the archive", xlang_library.read_bytes() == original)

        write(out / "direct.c", """\
char direct_payload[] = "XLANG_PROJECT_GC_DIRECT_PAYLOAD_820712";
const char *direct_unused(void) { return direct_payload; }
int gcc_direct_value(int n) { return n + 7; }
""")
        write(out / "member.c", """\
char member_payload[] = "XLANG_PROJECT_GC_MEMBER_PAYLOAD_820713";
const char *archive_unused(void) { return member_payload; }
int gcc_archive_value(int n) { return n + 23; }
""")
        write(out / "unselected.c", """\
char unselected_payload[] = "XLANG_PROJECT_GC_UNSELECTED_820714";
const char *unselected(void) { return unselected_payload; }
""")
        for name in ("direct", "member", "unselected"):
            run("GCC " + name, "gcc", "-O2", "-fno-lto", "-ffunction-sections",
                "-fdata-sections", "-c", name + ".c", "-o", pkg / (name + ".o"))
        run("indexed GCC archive", "ar", "rcs", pkg / "native.a",
            pkg / "member.o", pkg / "unselected.o")
        write(pkg / "api.xl", """\
export extern "xl_archive_live" func live(c_int n) as c_int
export extern "xl_archive_dead" func unused(c_int n) as c_int
export extern "gcc_direct_value" @no_raise func direct(c_int n) as c_int
export extern "gcc_archive_value" @no_raise func archived(c_int n) as c_int
""")
        write(pkg / "xlang.package.json", json.dumps({
            "format": "xlang-package-1", "name": "package", "version": "1.0.0", "abiVersion": "1",
            "artifact": {"kind": "source", "xlSources": ["api.xl"],
                         "runtimeSymbols": ["xl6CodeLeaseAcquireScoped", "xl6ForeignCallBegin"]},
            "links": ["./producer.a", "./direct.o", "./native.a"],
        }))
        entry = write(out / "main.xl", """\
import "./package"
func main(...) as int
    if package.archived(package.direct(package.live(c_int(6)))) != c_int(39)
        return 1
    end
    return 0
end
""")
        markers = (b"XLANG_PROJECT_GC_STATIC_PAYLOAD_820711",
                   b"XLANG_PROJECT_GC_DIRECT_PAYLOAD_820712",
                   b"XLANG_PROJECT_GC_MEMBER_PAYLOAD_820713")
        plain = link_app("plain", entry)
        require("untouched default retains payload from all selected inputs",
                all(marker in plain for marker in markers))
        require("unused archive member was never selected",
                b"XLANG_PROJECT_GC_UNSELECTED_820714" not in plain)
        trimmed = link_app("cli-gc", entry, "--gc-sections")
        require("CLI removes dead sections from xlang .a, GCC .o and GCC .a",
                all(marker not in trimmed for marker in markers))

        project = out / "app.xlp"
        project_config = {"format": "xlang-project-1", "kind": "exe", "entry": "main.xl"}
        for config, extra in [(True, []), (False, ["--gc-sections"])]:
            write(project, json.dumps(dict(project_config, gcSections=config)))
            image = link_app("project-" + str(config), project, *extra)
            require("project link trims with matching precedence " + str(config),
                    all(marker not in image for marker in markers))
        write(project, json.dumps(dict(project_config, gcSections="true")))
        run("reject malformed project GC setting", xl, "build", project,
            "-o", executable("invalid"), diagnostic="xlp gcSections requires a single boolean value")
        run("reject GC on run", xl, "run", entry, "--gc-sections",
            diagnostic="--gc-sections requires xl build")

        alternate = write(out / "alternate.xl", """\
import "./package"
func main(...) as int
    if package.unused(c_int(0)) != c_int(88)
        return 1
    end
    return 0
end
""")
        other_image = link_app("other-root", alternate, "--gc-sections")
        require("archive still provides the other exported function", markers[0] in other_image)

        c_main = write(out / "c_main.c", """\
extern int gcc_direct_value(int);
int main(void) { return gcc_direct_value(6) == 13 ? 0 : 1; }
""")
        c_image = link_app("pure-c-gc", c_main, "--gc-sections", "--link", pkg / "direct.o")
        require("C-only build applies linker GC", markers[1] not in c_image)

        shared_source = write(out / "shared.c", """\
#ifdef _WIN32
__declspec(dllexport)
#endif
int gc_shared_value(void) { return 42; }
""")
        shared_image = out / ("gc_shared.dll" if os.name == "nt" else "gc_shared.so")
        run("shared build", xl, "build", shared_source, "--shared", "--gc-sections",
            "-o", shared_image)
        library = ctypes.CDLL(str(shared_image))
        require("shared export is callable", library.gc_shared_value() == 42)

        require("consumer links leave the reusable archive intact",
                xlang_library.read_bytes() == original)
        report["passed"] = True
    finally:
        write(out / "report.json", json.dumps(report, indent=2) + "\n")
        print(f"passed={report['passed']} checks={len(report['checks'])} report={out / 'report.json'}")


if __name__ == "__main__":
    main()
