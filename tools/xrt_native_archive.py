"""Build native extension archives accepted by the embedded xlang linker."""

from pathlib import Path
from tempfile import TemporaryDirectory

from check_xjwt import run


# ANON_OBJECT_HEADER_BIGOBJ, version 2, IMAGE_FILE_MACHINE_AMD64.
BIGOBJ = bytes.fromhex("0000ffff02006486")
CLASS_ID = bytes.fromhex("c7a1bad1eebaa94baf20faf66aa4dcb8")


def _member(source, scratch, cwd, env):
    with source.open("rb") as fp:
        header = fp.read(56)
    if header[:8] != BIGOBJ or header[12:28] != CLASS_ID:
        return source
    # Some MinGW assemblers default to BigObj even for very small files.
    # TCC reads standard COFF with signed 16-bit section indices. Keep the
    # original input for the DLL and the build report, adapting only ar input.
    count = int.from_bytes(header[44:48], "little")
    if len(header) != 56 or not 0 < count <= 32767:
        raise ValueError(f"cannot represent {count} sections in standard COFF: {source}")
    target = scratch / source.name
    run(["objcopy", "-O", "pe-x86-64", source, target], cwd, env)
    with target.open("rb") as fp:
        if fp.read(4) != b"\x64\x86" + count.to_bytes(2, "little"):
            raise ValueError(f"COFF conversion changed section count: {source}")
    def symbols(path):
        return sorted(run(["nm", "-P", "-g", path], cwd, env).splitlines())
    if symbols(target) != symbols(source):
        raise ValueError(f"COFF conversion changed external symbols: {source}")
    return target


def native_archive(cwd, env, archive, *objects, flags="rcs"):
    if len({Path(p).name for p in objects}) != len(objects):
        raise ValueError(f"duplicate archive member in {archive}")
    with TemporaryDirectory(dir=cwd, prefix="coff-") as work:
        members = [_member(Path(src), Path(work).resolve(), cwd, env) for src in objects]
        run(["ar", flags, archive, *members], cwd, env)
