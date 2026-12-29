"""用 Python 标准库 csv 独立验证字段与方言，不以本库自读自写代替互操作。"""
import argparse
import csv
import io
import itertools
import json
from pathlib import Path
import random
import struct
import subprocess
import tempfile


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("driver", type=Path)
    parser.add_argument("work", type=Path)
    args = parser.parse_args()
    args.work.mkdir(parents=True, exist_ok=True)
    driver = str(args.driver.resolve())
    with tempfile.TemporaryDirectory(prefix="interop-", dir=args.work) as directory:
        checks = compare(driver, Path(directory))
    report = {"passed": len(checks), "checks": checks,
              "scope": "Python csv independent reader/writer; strict UTF-8/NUL rejection is the package contract"}
    (args.work / "results.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(f"CSV independent interoperability: {len(checks)} checks passed")


def compare(driver, work):
    model = work / "rows.bin"
    checks = []
    rng = random.Random(2919)
    alphabet = 'abc,;|\t\r\n "\'你好é😀'
    fixtures = [[], [[]], [[""]], [["a", "", "b"], ["", "", ""]],
                [["姓名", "note"], ["张三", 'a\r\nb, "quoted"'], ["😀", "é"]],
                [["界" * 30001, "x" * 70003]],
                [["".join(rng.choice(alphabet) for _ in range(rng.randrange(40)))
                  for _ in range(rng.randrange(6))] for _ in range(80)]]
    csv.field_size_limit(1 << 22)

    def run(cases, expected, reject=False):
        command = [driver]
        for case in cases:
            command.extend(case)
        result = subprocess.run(command, cwd=work, capture_output=True, timeout=30)
        if reject:
            if result.returncode != 1 or not result.stderr.startswith(b"CSV error 3:"):
                raise AssertionError(("expected CSV format error", result.returncode, result.stderr[:400]))
            return
        if result.returncode or result.stderr:
            raise AssertionError((cases[0][0], result.returncode, result.stderr[:400]))
        # 批量执行也逐条比对边界，包括完全没有记录的空文件。
        received = result.stdout.decode("ascii").replace("\r\n", "\n").split(".\n")
        if received != [expected] * len(cases) + [""]:
            raise AssertionError(("unexpected record batch", cases[0][0], index))

    dialects = list(itertools.product((",", ";", "|", "\t"), ('"', "'"), ("lf", "crlf"), (False, True)))
    for index, rows in enumerate(fixtures):
        wire = bytearray()
        for row in rows:
            wire += struct.pack("<I", len(row))
            for field in row:
                data = field.encode("utf-8") + b"\0"
                wire += struct.pack("<I", len(data)) + data
        model.write_bytes(wire)
        expected = "".join(str(len(row)) + "".join(":" + field.encode().hex() for field in row) + "\n"
                           for row in rows)
        bom = (index % 2) == 0
        writes, reads = [], []
        for number, (delimiter, quote, newline, quote_all) in enumerate(dialects):
            name = f"case-{number}.csv"
            writes.append(("write", model.name, name, delimiter, quote, newline, str(int(quote_all)), str(int(bom))))
            reads.append(("read", name, name, delimiter, quote, newline, "0", "0"))
        run(writes, "")
        for number, (delimiter, quote, newline, quote_all) in enumerate(dialects):
            encoded = work / f"case-{number}.csv"
            options = dict(delimiter=delimiter, quotechar=quote, doublequote=True,
                           quoting=csv.QUOTE_ALL if quote_all else csv.QUOTE_MINIMAL)
            actual = encoded.read_bytes()
            if actual.startswith(b"\xef\xbb\xbf") != bom:
                raise AssertionError(("unexpected BOM", index, number))
            text = actual.decode("utf-8-sig")
            if list(csv.reader(io.StringIO(text, newline=""), strict=True, **options)) != rows:
                raise AssertionError(("Python reader mismatch", index, number))
            checks.append(f"c-to-python-{index}-{ord(delimiter)}-{ord(quote)}-{newline}-{quote_all}")

            # Python 的 LF writer 不会引用裸 CR，输入用 CRLF 保证生成无歧义的标准 CSV。
            output = io.StringIO(newline="")
            csv.writer(output, lineterminator="\r\n", **options).writerows(rows)
            encoded.write_bytes((b"\xef\xbb\xbf" if bom else b"") + output.getvalue().encode())
            checks.append(f"python-to-c-{index}-{ord(delimiter)}-{ord(quote)}-{newline}-{quote_all}")
        run(reads, expected)
        for case in reads:
            (work / case[1]).unlink()

    encoded = work / "invalid.csv"
    for index, wire in enumerate((b'"unfinished', b'"closed"junk\r\n', b'"double""',
                                  b'a\x00b\n', b'\xff,ok\n', b'\xef\xbb')):
        encoded.write_bytes(wire)
        run([("read", encoded.name, encoded.name, ",", '"', "crlf", "0", "0")], "", reject=True)
        checks.append(f"strict-text-reject-{index}")
    return checks


if __name__ == "__main__":
    main()
