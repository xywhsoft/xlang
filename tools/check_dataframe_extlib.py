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


def asof_reference(db, lines, expected, counts):
    """Rank all qualifying pairs independently of the library's binary search."""
    rng = random.Random(725)
    base = 2 ** 53
    groups = [("茶", "1"), ("", ""), ("x\0y", ""), ("x", "y\0"), (None, "1"), ("", None)]
    probes = [(k, region, str(base + i), str(j)) for j, ((k, region), i) in enumerate(
        (group, offset) for group in groups for offset in range(-4, 9))]
    probes += [("茶", "1", None, "missing"), ("unmatched", "1", "0", "absent")]
    events = [(str(j), region, None if i is None else str(base + i), k)
              for j, ((k, region), i) in enumerate(
                  (group, offset) for group in groups for offset in (-2, 0, 0, 2, 4, 4, None))]
    rng.shuffle(probes)
    rng.shuffle(events)
    for name, columns, rows in (("probes", ["station", "region", "tick", "id"], probes),
                                ("events", ["value", "region", "stamp", "station"], events)):
        db.execute(f"CREATE TABLE {name}(" + ", ".join(c + " TEXT" for c in columns) + ")")
        db.executemany(f"INSERT INTO {name} VALUES (?,?,?,?)", rows)
        lines.append(f'auto {name} = dataframe.Frame({json.dumps(columns)})')
        for row in rows:
            literal = json.dumps(row, ensure_ascii=False).replace("\\u0000", "\\0")
            lines.append(f"{name}.appendNullable({literal})")
    delta = "(CAST(r.stamp AS INTEGER) - CAST(l.tick AS INTEGER))"
    for direction, comparison in (("backward", "<= 0"), ("forward", ">= 0"), ("nearest", "IS NOT NULL")):
        for exact in (True, False):
            for tolerance in (-1, 0, 3):
                where = [f"{delta} {comparison}", "l.station = r.station", "l.region = r.region"]
                if not exact:
                    where.append(f"{delta} != 0")
                if tolerance >= 0:
                    where.append(f"abs({delta}) <= {tolerance}")
                ties = "r.rowid" if direction == "forward" else f"CASE WHEN {delta} <= 0 THEN -r.rowid ELSE r.rowid END"
                rows = db.execute(
                    "WITH ranked AS (SELECT l.rowid AS seq,l.*,r.value,r.stamp,"
                    f"row_number() OVER (PARTITION BY l.rowid ORDER BY abs({delta}), {ties}) AS choice "
                    "FROM probes l LEFT JOIN events r ON " + " AND ".join(where) + ") "
                    "SELECT station,region,tick,id,value,stamp FROM ranked WHERE choice=1 ORDER BY seq"
                ).fetchall()
                assert len(rows) == len(probes)
                label = f"asof-{direction}-{int(exact)}-{tolerance}"
                counts[label] = len(rows)
                lines.extend([f'println("{label}")',
                              'dump(probes.asOfJoin(events,"tick","stamp",["station","region"],'
                              f'"{direction}",{tolerance},{json.dumps(exact)}))'])
                expected.append(label)
                expected.extend("|".join("-" if v is None else v.encode().hex() for v in row) for row in rows)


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
        # Give each side a stable ordinal independent of the key values.
        db.execute("CREATE TEMP VIEW combined AS "
                   "SELECT 0 AS batch, rowid AS pos, k, part, l, x, NULL AS y, NULL AS r FROM a "
                   "UNION ALL SELECT 1, rowid, k, part, NULL, NULL, y, r FROM b")
        lines.extend(['auto combined = a.concat(b, "outer")', 'auto common = a.concat(b, "inner")'])
        for mode, expr, cols in (
                ("outer", "combined", "k, part, l, x, y, r"),
                ("inner", "common", "k, part"),
                ("strict", 'a.select(["k","part"]).concat(b.select(["part","k"]))', "k, part")):
            rows = db.execute(f"SELECT {cols} FROM combined ORDER BY batch, pos").fetchall()
            label = f"concat-{mode}"
            counts[label] = len(rows)
            lines += [f'println("{label}")', f"dump({expr})"]
            expected.append(label)
            expected.extend("|".join("-" if v is None else v.encode().hex() for v in row) for row in rows)

        for group, columns, keys, table, fields in (
                ("single", "k", '["k"]', "combined", "k, part, l, x, y, r"),
                ("pair", "k, part", '["k","part"]', "combined", "k, part, l, x, y, r"),
                ("row", "k, part", "null", "common", "k, part")):
            for keep, method in (("first", "row_number()"), ("last", "row_number()"), ("none", "count(*)")):
                order = {"first": " ORDER BY batch, pos", "last": " ORDER BY batch DESC, pos DESC",
                         "none": ""}[keep]
                rows = db.execute(f"SELECT {fields}, {method} OVER (PARTITION BY {columns}{order}) "
                                  "FROM combined ORDER BY batch, pos").fetchall()
                label = f"duplicates-{group}-{keep}"
                lines.extend([f'println("{label}")', f'for flag in {table}.duplicated({keys},"{keep}")',
                              '    println(int(flag))', 'end', f'dump({table}.dropDuplicates({keys},"{keep}"))'])
                expected.append(label)
                expected.extend("1" if row[-1] > 1 else "0" for row in rows)
                kept = [row[:-1] for row in rows if row[-1] == 1]
                expected.extend("|".join("-" if v is None else v.encode().hex() for v in row) for row in kept)
                counts[label + "-flags"] = len(rows)
                counts[label + "-kept"] = len(kept)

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
        sales = [(str(i), rng.choice(labels), rng.choice(amounts), str(i % 7)) for i in range(151)]
        db.execute("CREATE TABLE sales(id TEXT, label TEXT, amount TEXT, region TEXT)")
        db.executemany("INSERT INTO sales VALUES(?,?,?,?)", sales)
        lines.append('auto sales = dataframe.Frame(["id","label","amount","region"])')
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
        # Only row_number uses the input position to break ties. All other
        # functions must treat equal keys as peers, including pairs of NULLs.
        amount_key = 'dataframe.SortKey("amount",true,true,true)'
        order = "CAST(amount AS REAL) DESC NULLS FIRST"
        for group, fields, sort, ordering in (
                ("all", [], amount_key + ',dataframe.SortKey("label")', order + ", label ASC NULLS LAST"),
                ("label", ["label"], amount_key, order),
                ("compound", ["region", "label"], amount_key, order)):
            partition = "PARTITION BY " + ", ".join(fields) + " " if fields else ""
            for method in ("rank", "dense_rank", "row_number", "percent_rank", "cume_dist"):
                name = f"rank-{group}-{method}"
                stable = ", rowid" if method == "row_number" else ""
                rows = db.execute(f"SELECT id, {method}() OVER ({partition}ORDER BY {ordering}{stable}) "
                                  "FROM sales ORDER BY rowid").fetchall()
                counts[name] = len(rows)
                lines += [f'println("{name}")',
                          f'dump(sales.rankBy([{sort}],"result","{method}",{json.dumps(fields)})'
                          '.select(["id","result"]))']
                expected.append(name)
                for key, result in rows:
                    value = format(result, ".17g") if isinstance(result, float) else str(result)
                    expected.append(key.encode().hex() + "|" + value.encode().hex())
        asof_reference(db, lines, expected, counts)
    finally:
        db.close()
    source.write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")
    return source, "\n".join(expected) + "\n", counts


EXCHANGE = ROOT / "tools/fixtures/dataframe_delimited.xl"


def time_window_reference(lines):
    """Select each interval independently, including all peers at either endpoint."""
    import math
    import statistics

    rng = random.Random(9032)
    keys = [(None, ""), ("", ""), ("茶", "绿"), ("a", ":b"), ("a:", "b"), ("x\0y", "z")]
    records = [(*rng.choice(keys), None if i % 19 == 0 else 2**53 + rng.randrange(-23, 24),
                rng.choice([None, -5, -2, 0, 0.25, 1, 8, None])) for i in range(131)]
    lines.append('auto timed = dataframe.Frame(["site","zone","time","x"])')
    for a, b, stamp, value in records:
        row = [a, b, None if stamp is None else str(stamp), None if value is None else str(value)]
        literal = json.dumps(row, ensure_ascii=False).replace("\\u0000", "\\0")
        lines.append(f"timed.appendNullable({literal})")
    statistics_by_name = [
        ("rolling_count", 0, 1, len), ("rolling_min", 1, 1, min), ("rolling_max", 2, 1, max),
        ("rolling_sum", 1, 1, math.fsum), ("rolling_mean", 3, 1, statistics.mean),
        ("rolling_std", 2, 1, statistics.stdev), ("rolling_std", 1, 0, statistics.pstdev),
    ]
    cases = 0
    for partitioned in (False, True):
        args = ', ["site","zone"]' if partitioned else ''
        for closed, span in (("left", 1), ("right", 5), ("both", 8), ("neither", 12)):
            samples = []
            for a, b, t, _ in records:
                if t is None:
                    samples.append(None)
                    continue
                samples.append([x for c, d, tick, x in records
                                if (not partitioned or (a, b) == (c, d)) and tick is not None and x is not None
                                and (tick >= t - span if closed in ("left", "both") else tick > t - span)
                                and (tick <= t if closed in ("right", "both") else tick < t)])
            for op, minimum, ddof, aggregate in statistics_by_name:
                expected = ["-" if s is None or len(s) < minimum else format(aggregate(s), ".17g") for s in samples]
                lines.append(f'compare(timed.timeWindow("x","{op}","out","time",{span},"{closed}",'
                             f'{minimum},{ddof}{args}), "{",".join(expected)}")')
                cases += 1
    return {"rows": len(records), "cases": cases, "cellsPerMode": len(records) * cases}


def window_reference(work):
    """Recompute each result from the source slice, independent of the block algorithm."""
    import math
    import statistics

    rng = random.Random(8512)
    keys = [(None, ""), ("", ""), ("茶", "绿"), ("a", ":b"), ("a:", "b"), ("x\0y", "z")]
    records = [(*rng.choice(keys), rng.choice([None, None, -3, -1, 0, 0.125, 0.5, 2, 4])) for _ in range(157)]
    cases = [
        ("rolling_count", 4, 0, 1), ("rolling_min", 3, 1, 1), ("rolling_max", 7, 3, 1),
        ("rolling_sum", 4, 4, 1), ("rolling_mean", 7, 2, 1), ("rolling_std", 6, 2, 1),
        ("rolling_std", 5, 1, 0), ("rolling_mean", 200, 1, 1), ("rolling_sum", 1, 1, 1),
        *((op, 1, -1, 1) for op in ("cumsum", "cumprod", "cummin", "cummax")),
        ("shift", 2, -1, 1), ("shift", -3, -1, 1), ("diff", 2, -1, 1),
        ("pct_change", -1, -1, 1), ("pct_change", 1, -1, 1),
    ]

    def value(values, i, op, width, minimum, ddof):
        current = values[i]
        if op.startswith("rolling_"):
            sample = [x for x in values[max(0, i - width + 1):i + 1] if x is not None]
            if len(sample) < minimum:
                return None
            if op in ("rolling_count", "rolling_min", "rolling_max"):
                return {"rolling_count": len, "rolling_min": min, "rolling_max": max}[op](sample)
            if op == "rolling_std":
                return statistics.stdev(sample) if ddof else statistics.pstdev(sample)
            return (math.fsum if op == "rolling_sum" else statistics.mean)(sample)
        if op.startswith("cum"):
            if current is None:
                return None
            operation = {"cumsum": math.fsum, "cumprod": math.prod, "cummin": min, "cummax": max}[op]
            return operation(x for x in values[:i + 1] if x is not None)
        previous = values[i - width] if 0 <= i - width < len(values) else None
        if op == "shift":
            return previous
        if current is None or previous is None:
            return None
        if op == "diff":
            return current - previous
        return current / previous - 1 if previous else None

    lines = ['import dataframe', '',
             'func compare(dataframe.Frame result, string reference)',
             '    auto expected = string.split(reference, ",")',
             '    assert result.count() == expected.length',
             '    for i, item in expected',
             '        if item == "-"',
             '            assert result.isMissing(i,"out")',
             '        else',
             '            auto ok, want = float.tryParse(item)',
             '            auto valid, got = float.tryParse(result.value(i,"out"))',
             '            assert ok and valid and math.abs(got - want) <= 1e-12 * (1.0 + math.abs(want))',
             '        end', '    end', 'end', '',
             'auto a = dataframe.Frame(["station","category","x"])']
    for a, b, x in records:
        literal = json.dumps([a, b, None if x is None else str(x)], ensure_ascii=False).replace("\\u0000", "\\0")
        lines.append(f"a.appendNullable({literal})")
    for partitioned in (False, True):
        groups = {}
        for i, (a, b, x) in enumerate(records):
            groups.setdefault((a, b) if partitioned else (), []).append(i)
        keys_arg = ', ["station","category"]' if partitioned else ''
        for op, width, minimum, ddof in cases:
            expected = ["-"] * len(records)
            for rows in groups.values():
                values = [records[j][2] for j in rows]
                for index, j in enumerate(rows):
                    number = value(values, index, op, width, minimum, ddof)
                    if number is not None:
                        expected[j] = format(number, ".17g")
            lines.append(f'compare(a.window("x", "{op}", "out", {width}, {minimum}, {ddof}{keys_arg}), '
                         f'"{",".join(expected)}")')
    timed = time_window_reference(lines)
    source = work / "reference_windows.xl"
    source.write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")
    return source, {"rows": len(records), "cases": len(cases) * 2,
                    "cellsPerMode": len(records) * len(cases) * 2, "timeWindows": timed}


def reshape_reference(work):
    """Shuffle sparse measurements, then use Python tuples for independent cell and key lookups."""
    missing = "\\N"
    keys = [(missing, ""), ("", missing), ("", ""), (missing, missing), ("a:b", "c"), ("a", "b:c")]
    keys += [(f"站点{i % 7}", str(i // 7)) for i in range(120)]
    metrics = ["温度", "pH", "a,b", 'A"B', "湿度", "x:y", "time", "CO₂", "评分"]
    values = [missing, "", "0", "1.0", '"x"', "水,茶", "a\nb", "08"]
    rows = [[*key, metric, values[(i + 3*j) % len(values)]]
            for i, key in enumerate(keys) for j, metric in enumerate(metrics) if (i*7+j) % 5 != 0]
    random.Random(374).shuffle(rows)
    header = ["site", "day", "metric", "amount"]
    source = work / "measurements.csv"
    with source.open("w", encoding="utf-8", newline="") as fp:
        csv.writer(fp).writerows([header, *rows])
    groups = list(dict.fromkeys((a, b) for a, b, _, _ in rows))
    columns = list(dict.fromkeys(name for _, _, name, _ in rows))
    cells = {(a, b, name): cell for a, b, name, cell in rows}
    wide = [[*key, *(cells.get((*key, name), missing) for name in columns)] for key in groups]
    full = [[*key, name, cells.get((*key, name), missing)] for key in groups for name in columns]
    valid = [row for row in full if row[-1] != missing]
    return {"wide": [[*header[:2], *columns], *wide], "full": [header, *full], "valid": [header, *valid]}, {
        "inputSha256": sha(source), "rows": len(rows), "groups": len(groups), "metrics": len(columns),
        "absent": len(full) - len(rows), "melted": len(full), "nonMissing": len(valid)}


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
    reshape = ROOT / "tools/fixtures/dataframe_reshape.xl"
    builders["fixtures/dataframe_reshape.xl"] = sha(reshape)
    builders[EXCHANGE.relative_to(ROOT / "tools").as_posix()] = sha(EXCHANGE)
    dependency = XL.parent / "extlibs/csv"
    sdk = tree(dependency)
    if json.loads((dependency / "xlang.package.json").read_text(encoding="utf-8-sig"))["version"] != "1.0.0":
        raise ValueError("Expected csv 1.0.0")
    archive, package = build(work)
    fixture, expected, counts = sql_reference(work)
    rows, csv_info = csv_reference(work)
    windows, window_info = window_reference(work)
    expected_tables, reshape_info = reshape_reference(work)
    extra = [(fixture, expected), (EXCHANGE, ""), (windows, ""), (reshape, "")]
    samples = (package / "README.md").read_text(encoding="utf-8").split("```xlang\n")[1:]
    if not samples:
        raise ValueError("Missing README examples")
    for index, sample in enumerate(samples):
        source = work / f"readme-{index}.xl"
        source.write_text(sample.split("```", 1)[0], encoding="utf-8")
        extra.append((source, ""))
    exchanges = []
    tables = []

    def prepare(case, source):
        if source == reshape:
            tables.append(case)
            shutil.copyfile(work / "measurements.csv", case / "measurements.csv")
            return lambda mode: [mode]
        if source == EXCHANGE:
            exchanges.append(case)
            shutil.copyfile(work / "records.csv", case / "records.csv")
            return lambda mode: [mode + ".tsv"]
        return []

    tests = verify(package, None, work, extra=extra, prepare=prepare)
    table, = tables
    exchange, = exchanges
    for mode in ("jit", "aot"):
        for name, records in expected_tables.items():
            check_csv(table / f"{mode}-{name}.csv", records, ",")
        path = exchange / (mode + ".tsv")
        check_csv(path, rows, "\t")
        if sha(path) != csv_info["outputSha256"]:
            raise ValueError(f"TSV output bytes differ in {mode}")
    if tree(dependency) != sdk:
        raise ValueError("CSV dependency changed during verification")
    report = {
        "name": "dataframe", "platform": PLATFORM, "compiler": compiler, "sources": sources, "tests": tests,
        "installed": False, "archive": archive.as_posix(), "archiveSha256": sha(archive),
        "reference": {"sqlite": sqlite3.sqlite_version, "rows": counts, "totalRowsPerMode": sum(counts.values()),
                      "windows": window_info, "reshape": reshape_info},
        "builders": builders, "csv": csv_info, "dependencies": {"csv": sdk},
        "checks": ["check", "JIT", "AOT", "legacy statistics and orders, README examples",
                   "Python CSV input, exact TSV bytes and field values, missing marker collision and file rollback",
                   "pivot and melt with missing cells vs Python tuple keys, three complete CSV outputs",
                   "thirteen row window operations vs Python on whole input and compound partitions",
                   "six time-based windows, four boundary modes, duplicate times above 2^53 vs Python",
                   "SQLite rank, dense_rank, row_number, percent_rank and cume_dist in original row order",
                   "SQLite stable text, numeric and multiple sort keys with null placement, offset and limit",
                   "SQLite count, distinct, sum, mean and extrema for global, single and compound groups",
                   "SQLite UNION ALL, row_number and count vs aligned concatenation, duplicate flags and retained rows",
                   "SQLite ordered result comparison for one and two keys and a cross join",
                   "SQLite as-of joins by two keys, 3 directions, strict/inclusive times and 3 tolerances",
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
