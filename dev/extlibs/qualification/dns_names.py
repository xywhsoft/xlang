"""Compare the installed DNS name helpers with a label-based encoder, entirely offline."""
from itertools import product
from pathlib import Path
import argparse
import os
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[3]

PROBE = r"""
#include <stdio.h>
#include <string.h>
#define XRT_MODULE_VALUE_CONTAINER
#include "xrt.h"
#include "dns_native.h"

int main(void)
{
    char line[1024];
    while (fgets(line, sizeof(line), stdin)) {
        line[strcspn(line, "\r\n")] = 0;
        int valid = xdns_valid_name(line) != 0;
        char *text = xdns_encode_name(line);
        if (valid != (text != NULL)) return 2;
        if (xrtErrorKind(xrtGetError()) != (valid ? XERR_NONE : XERR_VALUE)) return 3;
        puts(text ? text : "-");
        xrtFree(text);
    }
    return ferror(stdin) || ferror(stdout);
}
"""


def names():
    for length in range(7):
        for parts in product("aZ0-._", repeat=length):
            yield "".join(parts)
    for length in (1, 2, 61, 62, 63, 64, 65):
        for prefix in ("", "A-", "X" * 63 + ".", ("Y" * 63 + ".") * 3):
            for suffix in ("", ".", "..", ".a", ".a."):
                yield prefix + "z" * length + suffix
    for count in range(124, 130):
        for suffix in ("", ".", ".."):
            yield ".".join(["7"] * count) + suffix
    yield from ("tea.local", "example.com.", "é.test", "茶.本地", "a" * 500)


def expected(name):
    labels = name.removesuffix(".").split(".")
    if any(not re.fullmatch(r"[A-Za-z0-9](?:[A-Za-z0-9-]{0,61}[A-Za-z0-9])?", part)
           for part in labels):
        return "-"
    wire = b"".join(bytes([len(part)]) + part.encode("ascii") for part in labels) + b"\0"
    return wire.hex() if len(wire) <= 255 else "-"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    platform = "win_x64" if os.name == "nt" else "linux_x64"
    parser.add_argument("--package", type=Path, default=ROOT / "release" / platform / "extlibs/dns")
    parser.add_argument("--include", type=Path, default=ROOT / "lib/xrt")
    args = parser.parse_args()
    package = args.package.resolve()
    cases = list(names())
    with tempfile.TemporaryDirectory(prefix="dns-names-") as directory:
        probe = Path(directory) / "probe.c"
        probe.write_text(PROBE, encoding="ascii")
        exe = probe.with_suffix(".exe")
        libs = ["-lws2_32", "-ladvapi32", "-liphlpapi"] if os.name == "nt" else ["-ldl", "-pthread"]
        subprocess.run([os.getenv("CC", "gcc"), "-std=c11", "-D_GNU_SOURCE", "-O1", "-Wall",
                        "-Wextra", "-Werror", "-I", args.include, "-I", package / "include",
                        probe, package / "dns_native.c", package / "test/xrt_runtime.c",
                        *libs, "-lm", "-o", exe], check=True)
        raw = subprocess.check_output([exe], input=("\n".join(cases) + "\n").encode(), timeout=120)
    actual = raw.decode("ascii").splitlines()
    if len(cases) != len(actual):
        raise SystemExit(f"expected {len(cases)} results, got {len(actual)}")
    bad = [(name, answer, got) for name, got in zip(cases, actual)
           if (answer := expected(name)) != got]
    print(f"dns name oracle: {len(cases)} cases, {len(bad)} mismatches")
    for name, answer, got in bad[:4]:
        print(f"{name!a} expected {answer} got {got}")
    return int(bool(bad))


if __name__ == "__main__":
    raise SystemExit(main())
