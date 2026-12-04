"""从已验收归档补齐 Linux 发布目录；不覆盖不同内容的现有文件。"""

import argparse
from functools import cache
import hashlib
import json
from pathlib import Path, PurePosixPath
import re
import shutil
import zipfile


LINUX = "release/linux_x64/"
WINDOWS = "release/win_x64/"
EVIDENCE = "dev/release-materials/provenance/"
HOST = ("xl", "libxl.so", "libxlc.so")


def digest(data):
    return hashlib.sha256(data).hexdigest()


@cache
def file_hash(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def checked_evidence(record):
    path = Path(record["path"])
    if path.stat().st_size != record["bytes"] or file_hash(path) != record["sha256"].lower():
        raise ValueError(f"evidence changed: {path}")
    return path


def safe_path(name):
    path = PurePosixPath(name)
    if path.is_absolute() or any(part in {".", ".."} or ":" in part or "\\" in part for part in path.parts):
        raise ValueError(f"invalid archive path: {name}")
    return path


def input_hashes(record):
    result = {}
    for line in checked_evidence(record).read_text(encoding="utf-8-sig").splitlines():
        match = re.fullmatch(r"([a-fA-F0-9]{64}) [ *](.+)", line)
        if not match:
            raise ValueError(f"invalid fingerprint: {line}")
        sha, name = match.groups()
        if not name.startswith("/"):
            result[safe_path(name).as_posix()] = sha.lower()
    return result


def collect(root, receipt):
    report = json.loads((root / receipt).read_text(encoding="utf-8-sig"))
    name = report["package"]
    if not re.fullmatch(r"[A-Za-z][A-Za-z0-9_.-]*", name) or report["status"] != "G":
        raise ValueError(f"not a qualified package: {name}")
    linux = report["linux"]
    gate = checked_evidence(linux.get("report") or linux.get("result") or linux["gate"])
    if not re.search(r"(?m)^(?:exit|status)=0\s*$|(?m:^.*gate.*\bPASS\b.*$)",
                     gate.read_text(encoding="utf-8-sig")):
        raise ValueError(f"no passing Linux gate: {gate}")
    archive = checked_evidence(report.get("archive") or report.get("candidateArchive") or report["sourceArchive"])
    proof = input_hashes(linux.get("inputs") or linux["inputHashes"])
    if "finalTest" in linux:
        proof.update(input_hashes(linux["finalTest"]))
    for path in [LINUX + name for name in HOST] + [f for f in proof if f.startswith(LINUX + "include/")]:
        if file_hash(root / path) != proof[path]:
            raise ValueError(f"Linux release host or SDK is no longer the tested build: {path}")

    with zipfile.ZipFile(archive) as bundle:
        items = {safe_path(info.filename).as_posix(): info for info in bundle.infolist() if not info.is_dir()}
        if len(items) != sum(not info.is_dir() for info in bundle.infolist()):
            raise ValueError(f"duplicate file in {archive}")
        prefixes = [p.removesuffix("/xlang.package.json") + "/" for p in items
                    if p.endswith(f"/{name}/xlang.package.json") or p == f"{name}/xlang.package.json"]
        if len(prefixes) != 1:
            raise ValueError(f"cannot find unique manifest for {name}: {archive}")
        prefix = prefixes[0]
        dest_prefix = LINUX + f"extlibs/{name}/"
        files = {}
        for member, info in sorted(items.items()):
            if member.startswith(prefix):
                path = dest_prefix + member.removeprefix(prefix)
            elif member.startswith("examples/"):
                path = LINUX + member
            else:
                continue
            data = bundle.read(info)
            sha = digest(data)
            if path.startswith(dest_prefix) and file_hash(root / (WINDOWS + path.removeprefix(LINUX))) != sha:
                raise ValueError(f"archive does not match the current Windows package: {path}")
            if path in proof and sha != proof[path]:
                if path.endswith("/README.md") or path == dest_prefix + "docs/site.html":
                    # 包内说明可能在门禁后定稿；仍须和已交付 Windows 字节一致。
                    if not path.startswith(dest_prefix):
                        raise ValueError(f"unverified finalized documentation: {path}")
                else:
                    raise ValueError(f"archive differs from tested bytes: {path}")
            if path not in proof and path.startswith(dest_prefix) and not path.endswith(".gitattributes"):
                raise ValueError(f"missing test fingerprint: {path}")
            if (root / path).exists() and file_hash(root / path) != sha:
                raise ValueError(f"would replace different release bytes: {path}")
            files[path] = data
        for path, sha in proof.items():
            if path.startswith(dest_prefix) and path not in files:
                raise ValueError(f"tested package file is missing from archive: {path}")
            if path.startswith(LINUX + "examples/") and path not in files:
                current = root / path
                if current.is_file() and file_hash(current) == sha:
                    files[path] = current.read_bytes()
                    continue
                source = root / (WINDOWS + path.removeprefix(LINUX))
                if current.exists() or not source.is_file() or file_hash(source) != sha:
                    raise ValueError(f"cannot restore the tested public example without replacing bytes: {path}")
                files[path] = source.read_bytes()

    manifest = json.loads(files[dest_prefix + "xlang.package.json"].decode("utf-8-sig"))
    if manifest["name"] != name or manifest.get("dependencies") or manifest["artifact"]["kind"] != "source":
        raise ValueError(f"package requires a separate dependency or artifact admission: {name}")
    return name, files, {"receipt": str(receipt), "receiptSha256": file_hash(root / receipt),
                         "archive": str(archive), "archiveSha256": file_hash(archive)}


def prepare(root, out, receipts):
    out.mkdir(parents=True, exist_ok=False)
    plan = {"packages": {}, "rejected": {}}
    for name in receipts:
        receipt = EVIDENCE + name + ".json"
        try:
            package, files, source = collect(root, receipt)
        except (OSError, ValueError, KeyError, zipfile.BadZipFile) as error:
            print(f"{name}: HOLD: {error}")
            plan["rejected"][name] = str(error)
            continue
        for path, data in files.items():
            target = out / "payload" / path
            target.parent.mkdir(parents=True, exist_ok=True)
            with target.open("xb") as stream:
                stream.write(data)
        plan["packages"][package] = dict(source, files={path: digest(data) for path, data in files.items()})
        print(f"{package}: {len(files)} archived and checked files")
    (out / "plan.json").write_text(json.dumps(plan, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    return 0 if plan["packages"] else 1


def install(root, out, names):
    plan = json.loads((out / "plan.json").read_text(encoding="utf-8"))
    if not names or set(names) - plan["packages"].keys():
        raise ValueError("install requires the names of individually accepted packages")
    for name in names:
        record = plan["packages"][name]
        if file_hash(root / record["receipt"]) != record["receiptSha256"]:
            raise ValueError(f"receipt changed: {name}")
        qualified, files, _ = collect(root, record["receipt"])
        if qualified != name or {path: digest(data) for path, data in files.items()} != record["files"]:
            raise ValueError(f"qualified inputs changed: {name}")
        for path, sha in record["files"].items():
            current = root / path
            if not path.startswith(LINUX) or file_hash(out / "payload" / path) != sha:
                raise ValueError(f"installation input changed: {path}")
            if current.exists() and file_hash(current) != sha:
                raise ValueError(f"would replace different release bytes: {path}")
        for path in record["files"]:
            current = root / path
            if current.exists():
                continue
            current.parent.mkdir(parents=True, exist_ok=True)
            with (out / "payload" / path).open("rb") as source, current.open("xb") as target:
                shutil.copyfileobj(source, target)
            if file_hash(current) != record["files"][path]:
                raise ValueError(f"copy verification failed: {path}")
        print(f"{name}: installed and verified {len(record['files'])} files")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("operation", choices=("prepare", "install"))
    parser.add_argument("names", nargs="+")
    parser.add_argument("--root", type=Path, default=Path.cwd())
    parser.add_argument("--out", required=True, type=Path)
    args = parser.parse_args()
    if args.operation == "prepare":
        return prepare(args.root.resolve(), args.out.resolve(), args.names)
    install(args.root.resolve(), args.out.resolve(), args.names)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
