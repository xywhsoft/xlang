"""Prepare the Win64 XGE archive for the embedded TinyCC linker."""

import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import tempfile


def sha(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def members(path):
    """Read regular GNU ar members, including the long names used by MinGW."""
    data = path.read_bytes()
    if not data.startswith(b"!<arch>\n"):
        raise ValueError(f"Expected a non-thin archive: {path}")
    names = b""
    pos = 8
    while pos < len(data):
        header = data[pos:pos + 60]
        if header[58:] != b"\x60\n":
            raise ValueError(f"Invalid ar header at {pos}")
        length = int(header[48:58])
        body = data[pos + 60:pos + 60 + length]
        if len(body) != length:
            raise ValueError("Truncated archive member")
        pos += 60 + length + length % 2
        name = header[:16].strip()
        if name == b"//":
            names = body
        elif name not in (b"/", b"/SYM64/"):
            if name.startswith(b"/"):
                offset = int(name[1:])
                name = names[offset:names.index(b"/\n", offset)]
            yield name.rstrip(b"/").decode("ascii"), body


def section_count(obj):
    if obj[:2] == b"\x64\x86":
        return int.from_bytes(obj[2:4], "little")
    if (obj[:4] == b"\0\0\xff\xff" and obj[6:8] == b"\x64\x86" and
            obj[12:28] == bytes.fromhex("c7a1bad1eebaa94baf20faf66aa4dcb8")):
        return int.from_bytes(obj[44:48], "little")
    raise ValueError("Expected an AMD64 COFF or BigObj member")


def prepare(engine, support, metadata, provenance, clang, inputs):
    """Keep the engine configuration and CRT membership of the verified build."""
    native = Path(metadata["source_root"])
    tools = {name: Path(shutil.which(name) or name).resolve() for name in ("ar", "nm", "objcopy")}
    clang = Path(clang).resolve()
    for path in [*tools.values(), clang, Path(__file__).resolve()]:
        inputs[str(path)] = sha(path)

    def syms(path, *options):
        text = subprocess.check_output([tools["nm"], *options, path], stderr=subprocess.PIPE)
        return {line.split()[-1] for line in text.splitlines() if line.strip() and not line.endswith(b":")}

    def convert(archive, work, rows):
        original = list(members(archive))
        if len(original) != len(rows):
            raise ValueError("Archive count differs from the native receipt")
        dest = work / archive.name
        subprocess.run([tools["objcopy"], "-O", "pe-x86-64", archive, dest], check=True)
        if syms(archive, "-g") != syms(dest, "-g"):
            raise ValueError(f"COFF conversion changed external symbols in {archive}")
        for (name, obj), (new_name, new), row in zip(original, members(dest), rows, strict=True):
            expected = row["member"] if archive == support else Path(row["object"]).name
            if name != expected or new_name != name or hashlib.sha256(obj).hexdigest() != row["sha256"]:
                raise ValueError(f"Unexpected archive member: {name}")
            if new[:2] != b"\x64\x86" or section_count(new) != section_count(obj):
                raise ValueError(f"Section count changed: {name}")
            if archive == support:
                row.update(sourceSha256=row["sha256"], sha256=hashlib.sha256(new).hexdigest(), bytes=len(new))
        dest.replace(archive)

    report = dict(sourceSha256=sha(engine), clang=str(clang), recompiled=[])
    imports = syms(engine, "-u")
    public = {s for s in syms(engine, "-g", "--defined-only") if s.startswith((b"xge", b"xui"))}
    with tempfile.TemporaryDirectory(dir=engine.parent) as tmp:
        work = Path(tmp)
        convert(support, work, provenance["members"])
        provenance.update(sourceSha256=provenance["sha256"], sha256=sha(support),
                          semantics="AMD64 COFF normalized for TinyCC. Source member order and external symbols preserved.")
        convert(engine, work, metadata["objects"])
        replacements = []
        for row in metadata["objects"]:
            obj = Path(row["object"])
            if sha(obj) != row["sha256"]:
                raise ValueError(f"Changed compiler input: {obj}")
            if b"__emutls_get_address" not in obj.read_bytes():
                continue
            # The MinGW libgcc emulation needs pthread startup priorities that
            # TinyCC does not link. Use PE TLS for these C translation units.
            # Keep function sections but group Clang's anonymous constants.
            if Path(row["source"]).suffix != ".c":
                raise ValueError("Unexpected non-C TLS dependency")
            deps = Path(row["dependencyRecord"])
            inputs[str(deps)] = sha(deps)
            for p, digest in json.loads(deps.read_bytes())["dependencies"].items():
                if sha(p) != digest:
                    raise ValueError(f"Changed native dependency: {p}")
                inputs[p] = digest
            flags = [flag for flag in row["flags"] if flag != "-fdata-sections"]
            target = work / obj.name
            args = ["--target=x86_64-w64-windows-gnu", "--sysroot=" + str(Path(row["compiler"]).parents[1]),
                    "-fno-emulated-tls", *flags, "-c", row["source"]]
            subprocess.run([clang, *args, "-o", target], cwd=native, check=True)
            replacements.append(target)
            report["recompiled"].append(dict(source=row["source"], flags=args, sha256=sha(target)))
        if replacements:
            subprocess.run([tools["ar"], "rDs", engine, *replacements], check=True)
        actual = syms(engine, "-u")
        if b"__emutls_get_address" in actual or (replacements and b"_tls_index" not in actual):
            raise ValueError("The static engine must use PE TLS")
        if any(s.lstrip(b"_").startswith(b"xrt") for s in imports ^ actual):
            raise ValueError("The XRT import set changed")
        if public != {s for s in syms(engine, "-g", "--defined-only") if s.startswith((b"xge", b"xui"))}:
            raise ValueError("The public XGE/XUI symbol set changed")
    report["sha256"] = sha(engine)
    return report
