"""Verify the Git extension with isolated worktrees, native Git and loose object decoding."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import platform
import re
import shutil
import subprocess
import sys
import tempfile
from unittest.mock import patch
import zlib

from check_ml_extlibs import PLATFORM, ROOT, XL, archive_package, command, compiler_identity, sha, tree, verify


BINDING = ROOT / "lib/bindings/git"
LESSON = ROOT / "examples/learn/extlibs/git/02_compare_demonstration_hash.xl"
PAYLOAD = b"\x00\xfftea\r\n\x00"


def build(work):
    package = work / "extlibs/git"
    shutil.copytree(BINDING, package)
    return archive_package(package, work)


def git(root, *args, data=b""):
    result = subprocess.run(["git", *args], cwd=root, capture_output=True, input=data, timeout=60)
    if result.returncode:
        raise ValueError(f"git {args} failed: {result.stderr!r}")
    return result.stdout


def object_data(root, oid, kind):
    if not re.fullmatch("[0-9a-f]{40}", oid):
        raise ValueError(f"Invalid object ID {oid}")
    loose = root / ".git/objects" / oid[:2] / oid[2:]
    raw = zlib.decompress(loose.read_bytes())
    header, body = raw.split(b"\0", 1)
    if header != f"{kind} {len(body)}".encode() or hashlib.sha1(raw).hexdigest() != oid:
        raise ValueError(f"Invalid {kind} object")
    return body


def inspect(root):
    git(root, "fsck", "--strict", "--no-dangling")
    first, second, blob = root.with_suffix(".txt").read_text(encoding="utf-8").splitlines()
    if git(root, "rev-parse", "refs/heads/snapshot", "refs/heads/trunk").decode().splitlines() != [first, second]:
        raise ValueError("Unexpected branch tips")
    if git(root, "status", "--porcelain=v1", "-z") or object_data(root, blob, "blob") != PAYLOAD:
        raise ValueError("Expected a clean worktree and an exact binary blob")
    for oid, name, parent, subject in [(first, "茶 叶 & [1].bin", "", "添加茶叶\n\n正文保留换行"),
                                       (second, "-新 文件.bin", first, "重命名")]:
        header, message = object_data(root, oid, "commit").decode().split("\n\n", 1)
        parents = [line[7:] for line in header.splitlines() if line.startswith("parent ")]
        if message != subject + "\n" or parents != ([parent] if parent else []):
            raise ValueError("Commit message or ancestry differs")
        if "\nauthor 茶农 <tea@example.invalid> " not in header:
            raise ValueError("Unexpected author")
        tree_id = header.splitlines()[0].removeprefix("tree ")
        if object_data(root, tree_id, "tree") != b"100644 " + name.encode() + b"\0" + bytes.fromhex(blob):
            raise ValueError("Wrong tree entry")
    return {"commits": [first, second], "blob": blob}


def seed(root):
    root.mkdir()
    git(root, "init", "-q", "--initial-branch=main", "--object-format=sha256")
    (root / "note.txt").write_bytes(b"tea")
    git(root, "add", "--", "note.txt")
    git(root, "-c", "user.name=Demo", "-c", "user.email=example@example.invalid",
        "commit", "-q", "-m", "保存第一份笔记")
    return git(root, "rev-parse", "HEAD").decode().strip()


def seed_comparison(root, parent):
    # Build two unreferenced commits without touching the index, HEAD or worktree.
    # NUL-delimited tree records can carry filenames Windows cannot check out.
    def blob(data):
        return git(root, "hash-object", "-w", "--stdin", data=data).decode().strip()

    def tree_id(entries):
        raw = b"".join(f"{mode} {kind} {oid}\t{name}\0".encode()
                       for mode, kind, oid, name in entries)
        return git(root, "mktree", "-z", data=raw).decode().strip()

    def commit(entries, base):
        return git(root, "-c", "user.name=Demo", "-c", "user.email=example@example.invalid",
                   "commit-tree", tree_id(entries), "-p", base, "-m", "目录对照").decode().strip()

    moved = blob(b"same file, different name\n")
    child = blob(b"line 1\nline 2\n")
    nested = tree_id([("100755", "blob", child, "茶\t叶\n脚本")])
    folder = ("040000", "tree", nested, "归档 [1]")
    before = commit([folder, ("100644", "blob", moved, "旧 名.txt"),
                     ("100644", "blob", blob(b"a\nb\n"), "item[1].txt"),
                     ("100644", "blob", blob(b"gone\n"), "item1.txt"),
                     ("100644", "blob", blob(b"\0old"), "sample.bin")], parent)
    after = commit([folder, ("100644", "blob", moved, "-新\t名.txt"),
                    ("100644", "blob", blob(b"a\nc\nd\n"), "item[1].txt"),
                    ("100644", "blob", blob(b"created\n"), "new.txt"),
                    ("100644", "blob", blob(b"\0new"), "sample.bin")], before)
    if len(git(root, "ls-tree", "-rz", after).split(b"\0")) != 6:
        raise ValueError("Missing comparison fixture entries")
    return before, after, child


def seed_lines(root, parent):
    """Unreferenced commits keep the worktree untouched while exercising line shifts."""
    def commit(base, text, title):
        entries = []
        for name, data in [("empty", b""), ('记录\t"甲".txt', text)]:
            oid = git(root, "hash-object", "-w", "--stdin", data=data).decode().strip()
            entries.append(f"100644 blob {oid}\t{name}\0".encode())
        tree = git(root, "mktree", "-z", data=b"".join(entries)).decode().strip()
        return git(root, "-c", "user.name=编辑 甲", "-c", "user.email=edit@example.invalid",
                   "commit-tree", tree, "-p", base, "-m", title).decode().strip()

    original = commit(parent, "甲\n\t乙 \r\n\n末行".encode(), "录入文本")
    edited = commit(original, "插入\n 甲\n\t乙 \r\n\n末行".encode(), "缩进与插入")
    return original, edited


def seed_graph(root, tip, after):
    """Two children with reversed merge parents and an independent root. No refs or checkout."""
    tree_id = git(root, "rev-parse", tip + "^{tree}").decode().strip()

    def node(subject, *parents):
        args = [arg for parent in parents for arg in ("-p", parent)]
        return git(root, "-c", "user.name=Demo", "-c", "user.email=example@example.invalid",
                   "commit-tree", tree_id, *args, "-m", subject).decode().strip()

    side = node("并行记录", tip)
    return side, node("合并一", after, side), node("合并二", side, after), node("独立记录")


def exercise(work, package):
    cases = {}
    sentinel = work / "unused.index"
    config = work / "gitconfig"
    config.write_text("[core]\n    autocrlf = false\n[gc]\n    auto = 0\n", encoding="utf-8")
    data = [b"", "绿茶".encode(), b"a\x00b", b"a\r\nb", b"tea\n", bytes(range(256)) * 20]

    def prepare(case, source):
        cases[source.name] = case
        if source.name == "history.xl":
            return [str(external), "note.txt"]
        if source.name == "line_origins.xl":
            return [str(external), *comparison[:2], *lines]
        if source.name == "annotate.xl":
            return lambda mode: [str(external), "item[1].txt", comparison[1], mode + ".txt"]
        if source.name == "changes.xl":
            return lambda mode: [str(external), *comparison[:2], mode + ".txt"]
        if source.name == "graph.xl":
            return [str(external), *comparison[:2], *graph]
        if source.name == "revisions.xl":
            return lambda mode: [str(external), graph[0], comparison[1], mode + ".txt"]
        if source.name == "comparison.xl":
            return [str(external), *comparison]
        if source.name == "blob_ids.xl":
            (case / "binary.dat").write_bytes(data[-1])
            return lambda mode: [mode + ".ids"]
        if source.name in ("repository.xl", "errors.xl"):
            return lambda mode: [mode]
        return []

    isolated = {key: value for key, value in os.environ.items() if not key.startswith("GIT_")}
    isolated.update(GIT_CONFIG_NOSYSTEM="1", GIT_CONFIG_GLOBAL=str(config), GIT_DEFAULT_HASH="sha1",
                    GIT_CEILING_DIRECTORIES=str(work.parent), GIT_ATTR_NOSYSTEM="1")
    with patch.dict(os.environ, isolated, clear=True):
        external = work / "external"
        tip = seed(external)
        comparison = seed_comparison(external, tip)
        lines = seed_lines(external, tip)
        graph = seed_graph(external, tip, comparison[1])
        expected = [git(work, "hash-object", "--stdin", data=item).decode().strip() for item in data]
        with patch.dict(os.environ, GIT_INDEX_FILE=str(sentinel)):
            tests = verify(package, None, work, prepare=prepare)
        if (sentinel.exists() or git(external, "status", "--porcelain") or len(tip) != 64
                or git(external, "rev-parse", "HEAD").decode().strip() != tip):
            raise ValueError("Repository isolation failed")
        results = {}
        for mode in ("jit", "aot"):
            annotated = (cases["annotate.xl"] / f"{mode}.txt").read_bytes()
            expected_lines = (f"1 {comparison[0]} Demo a\n2 {comparison[1]} Demo c\n3 {comparison[1]} Demo d\n")
            if annotated != expected_lines.encode():
                raise ValueError(f"Incorrect line origins: {annotated!r}")
            summary = (cases["changes.xl"] / f"{mode}.txt").read_text(encoding="utf-8")
            if summary != "快照条目 5，变更 5，文本行 +3 -2，二进制 1":
                raise ValueError(f"Unexpected revision summary: {summary!r}")
            revisions = (cases["revisions.xl"] / f"{mode}.txt").read_text(encoding="utf-8")
            if revisions.splitlines() != ["左侧独有 1，右侧独有 2", f"共同祖先 {tip}", f"{comparison[1]} 目录对照",
                                          f"{comparison[0]} 目录对照", f"{tip} 保存第一份笔记"]:
                raise ValueError(f"Unexpected graph report: {revisions!r}")
            actual = (cases["blob_ids.xl"] / f"{mode}.ids").read_text(encoding="utf-8").splitlines()
            if expected != actual:
                raise ValueError("Object IDs differ from git hash-object")
            results[mode] = inspect(cases["repository.xl"] / mode)
        release = XL.parent / "extlibs"
        manifest = release / "git/xlang.package.json"
        legacy = manifest.exists() and json.loads(manifest.read_text(encoding="utf-8-sig"))["version"] == "1.0.0"
        if legacy:
            env = dict(os.environ, XLANG_PACKAGE_PATH=str(release))
            if command([XL, "run", LESSON], work, env) != "6\n40\nfalse\n":
                raise ValueError("Released 1.0.0 demonstration changed")
    return tests, {"git": git(work, "--version").decode().strip(), "sha256Repository": tip, "legacyLesson": legacy,
                   "comparison": {"before": comparison[0], "after": comparison[1], "nestedBlob": comparison[2]},
                   "lineOrigins": {"original": lines[0], "edited": lines[1], "reportLines": 3},
                   "graph": dict(zip(("side", "merged", "reverse", "isolated"), graph)),
                   "blobIds": expected, "results": results}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--work", type=Path, required=True)
    parser.add_argument("--verify-rebuild", action="store_true")
    args = parser.parse_args()
    base = args.work.resolve()
    if base.is_relative_to(ROOT) or sys.version_info < (3, 12):
        parser.error("Choose an external work directory and Python 3.12+")
    if platform.system() not in ("Windows", "Linux") or platform.machine().lower() not in ("amd64", "x86_64"):
        parser.error("Use Windows or Linux x64")
    base.mkdir(parents=True, exist_ok=True)
    work = Path(tempfile.mkdtemp(prefix=f"git-{PLATFORM}-", dir=base))
    print(work, flush=True)
    compiler, sources = compiler_identity(), tree(BINDING)
    builders = {name: sha(ROOT / "tools" / name) for name in
                ("check_git_extlib.py", "check_ml_extlibs.py", "check_core_extlibs.py")}
    archive, package = build(work)
    tests, reference = exercise(work, package)
    report = {
        "name": "git", "platform": PLATFORM, "compiler": compiler, "sources": sources, "tests": tests,
        "installed": False, "archive": archive.as_posix(), "archiveSha256": sha(archive),
        "reference": reference, "builders": builders,
        "checks": ["check", "JIT", "AOT", "git hash-object for text, NULs and binary input",
                   "git fsck, decoded commit, tree and blob bytes, authors, branches, parent links",
                   "rename, literal paths, index isolation, invalid arguments, failed commit and retry",
                   "tree browsing and numstat for literal paths, rename, add, delete, binary and text changes",
                   "blame on shifted, renamed and quoted paths, whitespace, empty files, ranges and CRLF",
                   "history pagination, first parent, literal file and directory queries, renamed path tracking",
                   "divergence and merge bases on identical, linear, forked, unrelated and criss-cross histories",
                   "read external SHA-256 repository and verify version-specific lesson output"],
    }
    if args.verify_rebuild:
        other = Path(tempfile.mkdtemp(prefix=f"git-{PLATFORM}-repeat-", dir=base))
        second, _ = build(other)
        if sha(archive) != sha(second):
            raise ValueError(f"Rebuild differs: {second}")
        report["rebuild"] = {"archive": second.as_posix(), "archiveSha256": sha(second)}
        report["checks"].append("byte-identical archives built in separate directories")
    if compiler_identity() != compiler or tree(BINDING) != sources:
        raise RuntimeError("Compiler or bindings changed during verification")
    if any(sha(ROOT / "tools" / name) != digest for name, digest in builders.items()):
        raise RuntimeError("Verification tools changed during verification")
    (work / "verification.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(f"Verified {len(tests)} cases in {package}")


if __name__ == "__main__":
    main()
