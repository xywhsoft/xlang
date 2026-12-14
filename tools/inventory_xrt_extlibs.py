"""Index the pinned XRT declaration headers before module and platform selection.

This reads the generated headers, not preprocessed compiler output. Its scope is
the XRT generator's C subset. Keep original declarations, branch conditions and
line numbers for review. Export and runtime evidence belong in separate receipts.
"""

import argparse
from bisect import bisect_right
import hashlib
import json
from pathlib import Path
import re
import subprocess

from snapshot_xrt_extlibs import DEFAULT_OUT as BASELINE, read_blobs


DEFAULT_OUT = BASELINE.with_name("declarations.json")
LITERAL = r'''"(?:\\.|[^"\\])*"|'(?:\\.|[^'\\])*' '''
LEXEME = re.compile(r"(?P<comment>/\*.*?\*/|//[^\n]*)|" + LITERAL, re.S | re.X)
PUNCTUATION = re.compile(LITERAL + r"|[(){}\[\];,]", re.X)
DECLARATION = re.compile(r"^[ \t]*(?P<kind>\w+_API|static\s+inline|typedef|enum|struct|union)\b", re.M)
CALLBACK = re.compile(r"\(\s*\*\s*(\w+)\s*\)\s*\(")
FUNCTION = re.compile(r"^[^(){};]+?\b(\w+)\s*\(")
SECTIONS = ("functions", "inline", "callbacks", "callbackFields", "records", "aliases", "enumerators", "macros")


def blank(match):
    return re.sub(r"[^\n]", " ", match.group())


def prepare(text):
    """Mask directives, retaining line coordinates and conditional alternatives."""
    text = LEXEME.sub(lambda m: blank(m) if m.lastgroup == "comment" else m.group(), text)
    guards, conditions, macros, lines = [], [], [], []
    start = 1
    for logical in re.finditer(r"(?:[^\n]*\\\n)*[^\n]*(?:\n|$)", text):
        raw = logical.group()
        if not raw:
            break
        line = raw.replace("\\\n", "").strip()
        conditions.extend([tuple(guards)] * len(raw.splitlines()))
        if line.startswith("#"):
            directive = line[1:].lstrip()
            keyword = re.match(r"\w+", directive)
            op = keyword[0] if keyword else ""
            if op in ("ifdef", "ifndef", "if"):
                guards.append(directive)
            elif op in ("elif", "else", "endif") and not guards:
                raise ValueError(f"unmatched #{op} at line {start}")
            elif op in ("elif", "else"):
                guards[-1] += " / " + directive
            elif op == "endif":
                guards.pop()
            elif op == "define":
                macro = re.fullmatch(r"define\s+(\w+)(.*)", directive)
                if macro:
                    name, value = macro.groups()
                    # Exclude build switches, include guards and visibility decorations.
                    if (value.strip() and not name.endswith("_API") and "_DECLARATIONS" not in name
                            and "_FEATURE_" not in name and "_MODULE_" not in name):
                        macros.append((name, start, directive))
            lines.append("\n" * raw.count("\n"))
        else:
            lines.append(raw)
        start += raw.count("\n")
    if guards:
        raise ValueError("unclosed conditional in declaration header")
    return "".join(lines), conditions, macros


def statements(text, delimiter, start=0):
    """Yield slices split only at top level, keeping nested unions and callbacks."""
    stack = []
    for match in PUNCTUATION.finditer(text, start):
        token = match.group()
        if token in ("(", "[", "{"):
            stack.append(token)
        elif token in (")", "]", "}"):
            if not stack or stack.pop() != {")": "(", "]": "[", "}": "{"}[token]:
                raise ValueError(f"unbalanced declaration near {text[match.start():match.start()+60]}")
        if not stack and token == delimiter:
            yield start, match.start()
            start = match.end()
    if stack:
        raise ValueError("incomplete declaration")
    if text[start:].strip():
        yield start, len(text)


def inventory(text):
    source, conditions, macros = prepare(text)
    starts = [0, *(m.end() for m in re.finditer("\n", source))]
    result = {name: {} for name in SECTIONS}

    def add(section, name, line, declaration, **details):
        entry = {"line": line, "guards": conditions[line - 1], "declaration": declaration.strip(), **details}
        result[section].setdefault(name, []).append(entry)

    for name, line, directive in macros:
        add("macros", name, line, directive)
    pos = 0
    while match := DECLARATION.search(source, pos):
        first = match.start()
        line = bisect_right(starts, first)
        kind = match["kind"]
        if kind.startswith("static"):
            end = source.index("{", first)
            declaration = source[first:end].strip()
            name = FUNCTION.match(declaration)
            if not name:
                raise ValueError(f"invalid inline signature at line {line}")
            add("inline", name[1], line, declaration)
            _, last = next(statements(source, "}", end))
            pos = last + 1
            continue
        _, end = next(statements(source, ";", first))
        pos = end + 1
        declaration = source[first:pos].strip()
        if not declaration.endswith(";") or re.search(r"\n[ \t]*(?:\w+_API|typedef)\s+\w", declaration):
            raise ValueError(f"unterminated declaration at line {line}")
        if kind.endswith("_API"):
            function = FUNCTION.match(declaration)
            if not function:
                raise ValueError(f"invalid public signature at line {line}")
            add("functions", function[1], line, declaration)
        elif "{" in declaration:
            record = re.fullmatch(r"(?:typedef\s+)?(struct|union|enum)\s*(\w*)\s*\{(.*)\}\s*(\w*)\s*;",
                                  declaration, re.S)
            if not record:
                raise ValueError(f"invalid record at line {line}")
            tag, tag_name, body, alias = record.groups()
            name = alias or tag_name or f"anonymous@{line}"
            body_start = source.index("{", first) + 1
            if tag == "enum":
                for left, right in statements(body, ","):
                    member = body[left:right].strip()
                    key = re.fullmatch(r"(\w+)(?:\s*=.+)?", member, re.S)
                    if not key:
                        raise ValueError(f"unknown enumerator {member} at line {line}")
                    offset = body_start + left
                    offset += len(body[left:right]) - len(body[left:right].lstrip())
                    add("enumerators", key[1], bisect_right(starts, offset), member, owner=name)
                add("records", name, line, declaration, kind=tag)
            else:
                fields = []
                for left, right in statements(body, ";"):
                    field = body[left:right]
                    fields.append(field.strip())
                    for callback in CALLBACK.finditer(field):
                        location = bisect_right(starts, body_start + left + callback.start())
                        add("callbackFields", f"{name}.{callback[1]}", location, field, owner=name)
                add("records", name, line, declaration, kind=tag, fieldDeclarations=fields)
        elif callback := CALLBACK.search(declaration):
            add("callbacks", callback[1], line, declaration)
        else:
            alias = re.search(r"(\w+)\s*;$", declaration)
            if not alias:
                raise ValueError(f"invalid typedef or forward declaration at line {line}")
            add("aliases", alias[1], line, declaration)
    return result


def render(value):
    return (json.dumps(value, ensure_ascii=False, indent=2, sort_keys=True) + "\n").encode("utf-8")


def collect(repository, baseline, details=None):
    revision = baseline["revision"]
    headers = {name: product["declarationHeader"] for name, product in baseline["products"].items()}
    blobs = read_blobs(repository, revision, [header["path"] for header in headers.values()])
    summary = {"schema": 1, "revision": revision, "scope": "declarations-before-preprocessing", "products": {}}
    if details:
        details.mkdir(parents=True, exist_ok=True)
    for name, header in headers.items():
        blob = blobs[header["path"]]
        if hashlib.sha256(blob).hexdigest() != header["sha256"]:
            raise ValueError(f"{name} declaration header differs from baseline")
        try:
            entries = inventory(blob.decode("utf-8"))
        except ValueError as error:
            raise ValueError(f"{name}: {error}") from error
        if not entries["functions"]:
            raise ValueError(f"no public functions found in {name}")
        payload = render({"product": name, "revision": revision, "header": header, **entries})
        summary["products"][name] = {
            "uniqueNames": {key: len(group) for key, group in entries.items()},
            "functionDeclarations": sum(map(len, entries["functions"].values())),
            "inventorySha256": hashlib.sha256(payload).hexdigest(),
        }
        if details:
            (details / (name + ".json")).write_bytes(payload)
    return summary


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xrt", type=Path, required=True)
    parser.add_argument("--out", type=Path, default=DEFAULT_OUT)
    parser.add_argument("--details", type=Path, help="write full per-product inventories to this external directory")
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    try:
        summary = collect(args.xrt, json.loads(BASELINE.read_bytes()), args.details)
        data = render(summary)
        if args.check:
            if args.out.read_text(encoding="utf-8") != data.decode("utf-8"):
                raise ValueError(f"stale declaration inventory: {args.out}")
        else:
            args.out.write_bytes(data)
    except (OSError, KeyError, ValueError, subprocess.CalledProcessError) as error:
        parser.exit(1, f"XRT inventory failed: {error}\n")
    print(f"{len(summary['products'])} declaration inventories at {summary['revision']}")


if __name__ == "__main__":
    main()
