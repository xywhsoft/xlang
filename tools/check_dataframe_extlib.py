"""Check nullable dataframe joins, aggregation and stable sorting against SQLite and verify an unpacked source package."""
import argparse
import csv
import json
from pathlib import Path
import platform
import random
import shutil
import sqlite3
import tempfile

from check_ml_extlibs import PLATFORM, ROOT, XL, archive_package, compiler_identity, sha, tree, verify


BINDING = ROOT / "lib/bindings/dataframe"


def build(work):
    package = work / "extlibs/dataframe"
    shutil.copytree(BINDING, package)
    return archive_package(package, work)


def sql_reference(work):
    """Compare complete result order, nulls, duplicate keys and values with SQLite."""
    rng = random.Random(1129)
    keys = [("x", "1"), ("", ""), ("a:", "b"), ("a", ":b"), ("x\0y", "1"), ("x", "1\0y"),
            ("茶", "绿"), (None, ""), ("", None), ("a", None), (None, None)]
    left = [(a, b, str(i), None if i % 7 == 0 else f"L{i}") for i, (a, b) in enumerate(
        keys + [("left", "only")] + rng.choices(keys, k=36))]
    right = [(f"R{i}", b, None if i % 9 == 0 else str(i), a) for i, (a, b) in enumerate(
        keys + [("right", "only")] + rng.choices(keys, k=24))]
    source = work / "sqlite_joins.xl"
    lines = ['import dataframe', '', 'func dump(dataframe.Frame frame)',
             '    for i in range(frame.count())', '        auto fields = frame.nullableRow(i)',
             '        array<string> encoded = []', '        for value in fields',
             '            if value == null', '                encoded.push("-")', '            else',
             '                encoded.push(Buffer(value).hex())', '            end', '        end',
             '        println(string.join(encoded, "|"))', '    end', 'end', '',
             'auto a = dataframe.Frame(["k", "part", "l", "x"])',
             'auto b = dataframe.Frame(["y", "part", "r", "k"])']
    for name, records in [("a", left), ("b", right)]:
        for row in records:
            literal = json.dumps(row, ensure_ascii=False).replace("\\u0000", "\\0")
            lines.append(f"{name}.appendNullable({literal})")
    db = sqlite3.connect(":memory:")
    expected = []
    counts = {}
    try:
        db.execute("CREATE TABLE a(k TEXT, part TEXT, l TEXT, x TEXT)")
        db.execute("CREATE TABLE b(y TEXT, part TEXT, r TEXT, k TEXT)")
        db.executemany("INSERT INTO a VALUES(?,?,?,?)", left)
        db.executemany("INSERT INTO b VALUES(?,?,?,?)", right)
        for keys_used in (["k"], ["k", "part"]):
            # In the single-key test, remove the second 'part' column to avoid a name collision.
            single = len(keys_used) == 1
            match = "a.k = b.k" if single else "a.k = b.k AND a.part = b.part"
            target = 'b.select(["y","r","k"])' if single else "b"
            fields = "a.k, a.part, a.l, a.x, b.y, b.r"
            right_fields = "b.k, " + ("a.part" if single else "b.part") + ", a.l, a.x, b.y, b.r"
            for how in ("inner", "left", "right", "outer", "semi", "anti"):
                if how == "inner":
                    sql = f"SELECT {fields} FROM a JOIN b ON {match} ORDER BY a.rowid,b.rowid"
                elif how == "right":
                    sql = f"SELECT {right_fields} FROM b LEFT JOIN a ON {match} ORDER BY b.rowid,a.rowid"
                elif how in ("semi", "anti"):
                    negate = "NOT " if how == "anti" else ""
                    sql = f"SELECT a.* FROM a WHERE {negate}EXISTS(SELECT 1 FROM b WHERE {match}) ORDER BY a.rowid"
                else:
                    sql = f"SELECT {fields} FROM a LEFT JOIN b ON {match} ORDER BY a.rowid,b.rowid"
                rows = db.execute(sql).fetchall()
                if how == "outer":
                    rows += db.execute(f"SELECT {right_fields} FROM b LEFT JOIN a ON {match} "
                                       "WHERE a.rowid IS NULL ORDER BY b.rowid").fetchall()
                label = f"{how}-{len(keys_used)}"
                lines += [f'println("{label}")', f'dump(a.joinOn({target}, {json.dumps(keys_used)}, "{how}"))']
                counts[label] = len(rows)
                expected.append(label)
                expected.extend("|".join("-" if v is None else v.encode("utf-8").hex() for v in row) for row in rows)
        rows = db.execute("SELECT l,y FROM a CROSS JOIN b ORDER BY a.rowid,b.rowid").fetchall()
        counts["cross"] = len(rows)
        lines += ['println("cross")', 'dump(a.select(["l"]).crossJoin(b.select(["y"])))']
        expected.append("cross")
        expected.extend("|".join(v.encode().hex() for v in row) for row in rows)
        # Include exact text keys with embedded NUL and null components. Group
        # ordering is by first source row, not collation order.
        for label, fields in (("aggregate-all", []), ("aggregate-k", ["k"]),
                              ("aggregate-compound", ["k", "part"])):
            prefix = ", ".join(fields) + ", " if fields else ""
            suffix = " GROUP BY " + ", ".join(fields) + " ORDER BY MIN(rowid)" if fields else ""
            rows = db.execute(f"SELECT {prefix}COUNT(*),COUNT(x),COUNT(DISTINCT x),"
                              "SUM(CAST(l AS REAL)),AVG(CAST(l AS REAL)),"
                              "MIN(CAST(l AS REAL)),MAX(CAST(l AS REAL)) FROM a" + suffix).fetchall()
            counts[label] = len(rows)
            lines.extend([f'println("{label}")', f'dump(a.aggregate({json.dumps(fields)}, ['
                          'dataframe.Measure("count"), dataframe.Measure("count","x"), '
                          'dataframe.Measure("nunique","x"), dataframe.Measure("sum","l"), '
                          'dataframe.Measure("mean","l"), dataframe.Measure("min","l"), '
                          'dataframe.Measure("max","l")]))'])
            expected.append(label)
            for row in rows:
                cells = [format(v, ".17g") if isinstance(v, float) else str(v) if v is not None else None for v in row]
                expected.append("|".join("-" if v is None else v.encode().hex() for v in cells))

        # Repeated values reveal unstable ties. Include both missing and empty
        # text, signed zero, embedded NUL, scientific notation and Unicode.
        labels = ["", "a", "a\0", "a\0b", "b", "茶", "猫", "🥛", None]
        amounts = ["-0", "0", "2", "2.0", "-10", "10", " 1e2 ", "0.125", None]
        sales = [(str(i), rng.choice(labels), rng.choice(amounts)) for i in range(151)]
        db.execute("CREATE TABLE sales(id TEXT, label TEXT, amount TEXT)")
        db.executemany("INSERT INTO sales VALUES(?,?,?)", sales)
        lines.append('auto sales = dataframe.Frame(["id","label","amount"])')
        for row in sales:
            literal = json.dumps(row, ensure_ascii=False).replace("\\u0000", "\\0")
            lines.append(f"sales.appendNullable({literal})")
        for name, command, clause in (
                ("order-text", 'sales.sort("label")', "label ASC NULLS LAST, rowid"),
                ("order-amount", 'sales.sort("amount",true,true,true)',
                 "CAST(amount AS REAL) DESC NULLS FIRST, rowid"),
                ("order-both", 'sales.orderBy([dataframe.SortKey("label",false,true),'
                 'dataframe.SortKey("amount",true,false,true)])',
                 "label DESC NULLS LAST, CAST(amount AS REAL) ASC NULLS FIRST, rowid"),
                ("order-page", 'sales.orderBy([dataframe.SortKey("amount",true,true),'
                 'dataframe.SortKey("label",false,false,true)],37,29)',
                 "CAST(amount AS REAL) DESC NULLS LAST, label ASC NULLS FIRST, rowid LIMIT 37 OFFSET 29")):
            rows = db.execute("SELECT * FROM sales ORDER BY " + clause).fetchall()
            counts[name] = len(rows)
            lines += [f'println("{name}")', f"dump({command})"]
            expected.append(name)
            expected.extend("|".join("-" if v is None else v.encode().hex() for v in row) for row in rows)
    finally:
        db.close()
    source.write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")
    return source, "\n".join(expected) + "\n", counts


EXCHANGE = ROOT / "tools/fixtures/dataframe_delimited.xl"


def csv_reference(work):
    """Use Python's csv reader and writer for both dialects and all independent field values."""
    values = ["", "茶", "a,b", 'x"y', "内\n换行", "行\r\n列", "a\tb", "🙂", "e\u0301", 'a,\t"b"\r\nc']
    rows = [["编号", "说明", "分类", "金额"]]
    output = [["编号", "金额", "说明", "分类"]]
    for i in range(2051):
        description = values[i % len(values)] if i < 2050 else '茶,"水"\t\n' * 8192
        kind = values[(i * 17 + 5) % len(values)]
        price = "\\N" if i % 7 == 0 else "" if i % 7 == 1 else str(i / 4)
        rows.append([str(i), description, kind, price])
        output.append([str(i), "NULL" if price == "\\N" else price, description, kind])
    for name, records, delimiter in [("records.csv", rows, ","), ("expected.tsv", output, "\t")]:
        path = work / name
        with path.open("w", encoding="utf-8-sig", newline="") as fp:
            csv.writer(fp, delimiter=delimiter, lineterminator="\r\n").writerows(records)
        check_csv(path, records, delimiter)
    return output, {"rows": len(rows) - 1, "columns": 4, "missing": 293,
                    "inputSha256": sha(work / "records.csv"), "outputSha256": sha(work / "expected.tsv")}


def check_csv(path, expected, delimiter):
    with path.open(encoding="utf-8-sig", newline="") as fp:
        if list(csv.reader(fp, delimiter=delimiter, strict=True)) != expected:
            raise ValueError(f"CSV values differ in {path}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--work", type=Path, required=True)
    parser.add_argument("--verify-rebuild", action="store_true")
    args = parser.parse_args()
    base = args.work.resolve()
    if base.is_relative_to(ROOT):
        parser.error("Use an external work directory")
    if platform.system() not in ("Windows", "Linux") or platform.machine().lower() not in ("amd64", "x86_64"):
        parser.error("Use Windows or Linux x64")
    base.mkdir(parents=True, exist_ok=True)
    work = Path(tempfile.mkdtemp(prefix=f"dataframe-{PLATFORM}-", dir=base))
    print(work, flush=True)
    compiler, sources = compiler_identity(), tree(BINDING)
    builders = {name: sha(ROOT / "tools" / name) for name in
                ("check_dataframe_extlib.py", "check_core_extlibs.py", "check_ml_extlibs.py")}
    builders[EXCHANGE.relative_to(ROOT / "tools").as_posix()] = sha(EXCHANGE)
    dependency = XL.parent / "extlibs/csv"
    sdk = tree(dependency)
    if json.loads((dependency / "xlang.package.json").read_text(encoding="utf-8-sig"))["version"] != "1.0.0":
        raise ValueError("Expected csv 1.0.0")
    archive, package = build(work)
    fixture, expected, counts = sql_reference(work)
    rows, csv_info = csv_reference(work)
    extra = [(fixture, expected), (EXCHANGE, "")]
    samples = (package / "README.md").read_text(encoding="utf-8").split("```xlang\n")[1:]
    if not samples:
        raise ValueError("Missing README examples")
    for index, sample in enumerate(samples):
        source = work / f"readme-{index}.xl"
        source.write_text(sample.split("```", 1)[0], encoding="utf-8")
        extra.append((source, ""))
    exchanges = []

    def prepare(case, source):
        if source == EXCHANGE:
            exchanges.append(case)
            shutil.copyfile(work / "records.csv", case / "records.csv")
            return lambda mode: [mode + ".tsv"]
        return []

    tests = verify(package, None, work, extra=extra, prepare=prepare)
    exchange, = exchanges
    for mode in ("jit", "aot"):
        path = exchange / (mode + ".tsv")
        check_csv(path, rows, "\t")
        if sha(path) != csv_info["outputSha256"]:
            raise ValueError(f"TSV output bytes differ in {mode}")
    if tree(dependency) != sdk:
        raise ValueError("CSV dependency changed during verification")
    report = {
        "name": "dataframe", "platform": PLATFORM, "compiler": compiler, "sources": sources, "tests": tests,
        "installed": False, "archive": archive.as_posix(), "archiveSha256": sha(archive),
        "reference": {"sqlite": sqlite3.sqlite_version, "rows": counts, "totalRowsPerMode": sum(counts.values())},
        "builders": builders, "csv": csv_info, "dependencies": {"csv": sdk},
        "checks": ["check", "JIT", "AOT", "legacy statistics and orders, README examples",
                   "Python CSV input, exact TSV bytes and field values, missing marker collision and file rollback",
                   "SQLite stable text, numeric and multiple sort keys with null placement, offset and limit",
                   "SQLite count, distinct, sum, mean and extrema for global, single and compound groups",
                   "SQLite ordered result comparison for one and two keys and a cross join",
                   "nullable projection, grouping, dropping, forward/backward fill, mean, zero and interpolation",
                   "duplicate keys and row limits, null, empty string, NUL, Unicode and column errors"],
    }
    if args.verify_rebuild:
        other = Path(tempfile.mkdtemp(prefix=f"dataframe-{PLATFORM}-repeat-", dir=base))
        second, _ = build(other)
        if sha(archive) != sha(second):
            raise ValueError(f"Rebuild differs: {second}")
        report["rebuild"] = {"archive": second.as_posix(), "archiveSha256": sha(second)}
        report["checks"].append("byte-identical archives built in separate directories")
    if compiler_identity() != compiler or tree(BINDING) != sources:
        raise RuntimeError("Compiler or binding changed during verification")
    if any(sha(ROOT / "tools" / name) != digest for name, digest in builders.items()):
        raise RuntimeError("Verification tools changed during verification")
    (work / "verification.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(f"Verified {len(tests)} cases in {package}")


if __name__ == "__main__":
    main()
