"""Build an EPUB from every combination of four LF, CRLF and CR line endings."""

import argparse
import hashlib
import os
from pathlib import Path
import subprocess
import tempfile
from xml.etree import ElementTree
from zipfile import ZipFile, ZIP_STORED


SOURCE = r'''import epub

func main(...) as int
    var meta = {"title": "Line endings", "language": "zh-CN",
        "identifier": "urn:xlang:test:epub-line-endings",
        "modified": "2026-08-01T00:00:00Z"}
    array chapters = []
    for a in ["\n", "\r\n", "\r"]
        for b in ["\n", "\r\n", "\r"]
            for c in ["\n", "\r\n", "\r"]
                for d in ["\n", "\r\n", "\r"]
                    string body = "# 甲" + a + "A & B" + b + "下一行" + c + "## <乙>" + d + "末段\r\r\n结尾\r"
                    chapters.append({"title": "章节", "text": body})
                end
            end
        end
    end
    assert chapters.length == 81
    assert epub.build(string(arg[1]), meta, chapters) > 0
    return 0
end
'''


def check(book):
    namespace = "{http://www.w3.org/1999/xhtml}"
    wanted = [("h1", "甲"), ("p", "A & B 下一行"), ("h2", "<乙>"),
              ("p", "末段"), ("p", "结尾")]
    with ZipFile(book) as archive:
        items = archive.infolist()
        if len(items) != 85 or archive.testzip() is not None:
            raise ValueError("Unexpected entry count or CRC")
        if items[0].filename != "mimetype" or items[0].compress_type != ZIP_STORED:
            raise ValueError("First entry must be the stored mimetype")
        if archive.read("mimetype") != b"application/epub+zip":
            raise ValueError("Mimetype mismatch")
        for i in range(1, 82):
            page = ElementTree.fromstring(archive.read(f"OEBPS/ch{i}.xhtml"))
            body = page.find(namespace + "body")
            if body is None or [(n.tag, n.text) for n in body] != [
                    (namespace + tag, text) for tag, text in wanted]:
                raise ValueError(f"Unexpected chapter structure or text in {i}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("xl", type=Path)
    parser.add_argument("work", type=Path, help="name and parent for a disposable workspace")
    parser.add_argument("--timeout", type=int, default=360)
    args = parser.parse_args()
    path = args.work.absolute()
    if path.exists():
        raise FileExistsError(path)
    parent = next(folder for folder in path.parents if folder.is_dir())
    with tempfile.TemporaryDirectory(dir=parent, prefix=path.name + "-") as temp:
        verify(args, Path(temp))


def verify(args, target):
    env = dict(os.environ, TEMP=str(target), TMP=str(target), TMPDIR=str(target))
    script, binary = target / "lines.xl", target / "lines.exe"
    script.write_bytes(SOURCE.encode())
    xl = args.xl.resolve()
    books = target / "jit.epub", target / "standalone.epub"
    for command in ([xl, "check", script], [xl, "run", script, "--", books[0]],
                    [xl, "build", script, "-o", binary], [binary, books[1]]):
        subprocess.run(command, check=True, timeout=args.timeout, env=env)
    for book in books:
        check(book)
    archive = books[0].read_bytes()
    if archive != books[1].read_bytes():
        raise ValueError("Archive bytes differ between JIT and standalone")
    print("EPUB bytes", len(archive), "SHA256", hashlib.sha256(archive).hexdigest())
    print("81 EPUB line-ending combinations: PASS")


if __name__ == "__main__":
    main()
