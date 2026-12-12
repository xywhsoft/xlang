"""Prepare MinGW x64 helper code for the xlang/TinyCC linker."""

import argparse
import os
from pathlib import Path
import struct
import subprocess
import tempfile


def code_members(archive, excluded):
    data = archive.read_bytes()
    if not data.startswith(b"!<arch>\n"):
        raise ValueError(f"expected an ordinary archive: {archive}")
    names = b""
    offset = 8
    while offset < len(data):
        entry = data[offset:offset + 60]
        if len(entry) != 60 or entry[58:] != b"`\n":
            raise ValueError(f"invalid archive header: {archive}")
        name = entry[:16].decode("ascii").strip()
        size = int(entry[48:58])
        member = data[offset + 60:offset + 60 + size]
        if len(member) != size:
            raise ValueError(f"truncated archive member: {archive}")
        offset += 60 + size + (size % 2)
        if name == "//":
            names = member
        elif name not in ("/", "/SYM64/"):
            if name.startswith("/"):
                name = names[int(name[1:]):].split(b"/\n", 1)[0].decode("ascii")
            else:
                name = name.rstrip("/")
            if name not in excluded and is_code_member(member):
                yield member


def is_code_member(member):
    if member.startswith(b"\0\0\xff\xff"):
        return False
    machine, count, _, _, _, optional, _ = struct.unpack_from("<HHIIIHH", member)
    if machine != 0x8664 or 20 + optional + 40 * count > len(member):
        raise ValueError("expected an AMD64 COFF object")
    sections = (member[i:i + 8] for i in range(20 + optional, 20 + optional + 40 * count, 40))
    return not any(name.startswith(b".idata$") for name in sections)


def tool_output(program, *args):
    return subprocess.check_output([program, *args], text=True, encoding="utf-8").strip()


def tcc_duplicate_members(nm, lib):
    # TinyCC already defines these and resolves them from the same CRT as the application.
    provided = {"__fixunsdfdi", "__faststorefence"}
    return {
        line.split()[0].rsplit(":", 2)[-2]
        for line in tool_output(nm, "-A", "--defined-only", lib).splitlines()
        if len(line.split()) >= 3 and line.split()[-1] in provided
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--gcc", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    gcc = args.gcc.resolve(strict=True)
    if tool_output(gcc, "-dumpmachine") != "x86_64-w64-mingw32":
        parser.error("--gcc must target x86_64-w64-mingw32")
    ar = gcc.with_name("ar.exe")
    nm = gcc.with_name("nm.exe")
    out = args.out.resolve()
    with tempfile.TemporaryDirectory(prefix="xl-mingw-", dir=out.parent) as temp:
        directory = Path(temp)
        files = []
        for name in ("libgcc.a", "libmingw32.a", "libmingwex.a", "libmsvcrt.a"):
            archive = Path(tool_output(gcc, "-print-file-name=" + name)).resolve(strict=True)
            excluded = tcc_duplicate_members(nm, archive)
            for i, payload in enumerate(code_members(archive, excluded)):
                obj = directory / f"{archive.stem}-{i}.o"
                obj.write_bytes(payload)
                files.append(obj.name)
        response = directory / "members.rsp"
        response.write_text("\n".join(files) + "\n", encoding="ascii")
        temporary_archive = directory / "support.a"
        subprocess.run([ar, "rcsD", temporary_archive.name, "@" + response.name],
                       cwd=directory, check=True)
        os.replace(temporary_archive, out)
        print(f"{out} ({len(files)} objects)")


if __name__ == "__main__":
    main()
