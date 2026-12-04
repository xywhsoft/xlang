"""Use the independent archive reader on all measured TAR files."""

from pathlib import Path
import sys
import tarfile


def check_normal(path):
    with tarfile.open(path, "r:") as archive:
        for index in range(4096):
            member = archive.next()
            if member is None or member.name != f"file-{index:04}.txt" or member.pax_headers:
                raise ValueError(f"{path}: unexpected USTAR member at {index}")
            if archive.extractfile(member).read() != b"x":
                raise ValueError(f"{path}: unexpected body at {index}")
        if archive.next() is not None:
            raise ValueError(f"{path}: excess entries")


def check_extended(path):
    with tarfile.open(path, "r:") as archive:
        names = ["p" * 155 + "/base.txt", "n" * 120, "link.txt"]
        prefix, pax, link = archive.getmembers()
        if [prefix.name, pax.name, link.name] != names or prefix.pax_headers:
            raise ValueError(f"{path}: USTAR/PAX name mismatch")
        if (pax.uid, pax.gid, pax.mtime, pax.uname, pax.gname) != (
            2**64 - 1, 2**63, -1, "a-long-user-name-over-32-test-byte", "a-long-group-name-over-32-test-byte"
        ):
            raise ValueError(f"{path}: extended metadata mismatch")
        if not link.islnk() or link.linkname != names[1]:
            raise ValueError(f"{path}: extended link mismatch")
        for member, body in [(prefix, b"prefix"), (pax, b"pax"), (link, b"pax")]:
            if archive.extractfile(member).read() != body:
                raise ValueError(f"{path}: extended body mismatch")


root = Path(sys.argv[1])
for name, check in [("normal", check_normal), ("extended", check_extended)]:
    original = root / f"old-{name}.tar"
    candidate = root / f"new-{name}.tar"
    if original.read_bytes() != candidate.read_bytes():
        raise ValueError(f"{name}: candidate archive bytes differ")
    check(candidate)
print("Python tarfile: 4096 USTAR + 3 extended entries, original bytes identical PASS")
