"""Match public literal constants in an installed xlang package to the selected XRT headers."""

import json
import re

from check_xrt_package_inputs import member, read


# The existing URL API drops the leading X. List the exact exceptions so a
# new upstream spelling cannot silently match an unrelated language constant.
URL_ALIASES = {f"XURL_{key}": f"URL_{key}" for key in (
    "HAS_SCHEME", "HAS_AUTHORITY", "HAS_USERINFO", "HAS_HOST", "HAS_PORT",
    "HAS_QUERY", "HAS_FRAGMENT", "HOST_IP_LITERAL", "PORT_EMPTY", "PORT_VALUE",
)}
LIMITS = {
    "int": (-(1 << 63), (1 << 63) - 1), "int64": (-(1 << 63), (1 << 63) - 1),
    "c_int": (-(1 << 31), (1 << 31) - 1), "c_uint": (0, (1 << 32) - 1),
    "c_ushort": (0, 65535), "c_uchar": (0, 255),
    "uint64": (0, (1 << 64) - 1), "c_size": (0, (1 << 64) - 1),
}


def literals(sources):
    """Accept the simple unconditional declarations used by these packages."""
    result = {}
    for path, text in sources.items():
        for number, line in enumerate(text.splitlines(), 1):
            line = line.strip()
            if line.startswith(("#", "/*", "*/")):
                raise ValueError(f"review conditional or commented constants in {path}:{number}")
            if not re.match(r"export\s+const\b", line):
                continue
            match = re.fullmatch(r"export\s+const\s+(\w+)\s+(\w+)\s*=\s*(.+)", line)
            if not match:
                raise ValueError(f"unrecognized constant in {path}:{number}")
            kind, name, raw = match.groups()
            if name in result:
                raise ValueError(f"duplicate constant {name}")
            if kind == "c_size" and raw == "~c_size(0)":
                # Both supported SDK targets use 64-bit size_t.
                value = LIMITS[kind][1]
            elif kind == "string":
                # Accept quoted ASCII and escaped quotes only. Reject other escape
                # sequences rather than assuming that C and xlang interpret them alike.
                if not (raw.isascii() and raw.isprintable() and re.fullmatch(r'"(?:[^"\\]|\\")*"', raw)):
                    raise ValueError(f"review string literal {name}")
                value = json.loads(raw)
            else:
                cast = re.fullmatch(re.escape(kind) + r"\((.*)\)", raw)
                token = cast[1] if cast else raw
                if kind not in LIMITS or not re.fullmatch(r"-?(?:0|[1-9]\d*|0x[\da-fA-F]+)", token):
                    raise ValueError(f"review {kind} literal {name}")
                value = int(token, 0)
                low, high = LIMITS[kind]
                if not low <= value <= high:
                    raise ValueError(f"out-of-range {kind} literal {name}")
            result[name] = dict(type=kind, value=value, path=path, line=number)
    return result


def assertion(name, entry):
    value = entry["value"]
    if isinstance(value, str):
        literal = json.dumps(value)
        expr = (f'sizeof({name}) == sizeof({literal}) && '
                f'__builtin_memcmp(({name}), {literal}, sizeof({literal})) == 0')
    elif value < 0:
        # Check sign before conversion. UINT64_MAX and -1 are distinct.
        expr = f"({name}) < 0 && (long long)({name}) == (-{-value - 1}LL - 1LL)"
    else:
        expr = f"({name}) >= 0 && (unsigned long long)({name}) == {value}ULL"
    return f'_Static_assert({expr}, "xlang {name}");'


def compare(package, table, sources):
    exported = literals(sources)
    aliases = URL_ALIASES if package == "xhttp" else {}
    helpers = {name for name, rows in table["macros"].items()
               if "(" in rows[0]["declaration"].split()[1]}
    expected = set(table["enumerators"]) | (set(table["macros"]) - helpers)
    matched, missing, checks = {}, [], []
    used = set()
    for key in sorted(expected):
        names = [name for name in (key, aliases.get(key)) if name in exported]
        if not names:
            missing.append(key)
            continue
        matched[key] = {}
        for name in names:
            if name in used:
                raise ValueError(f"ambiguous language constant {name}")
            used.add(name)
            matched[key][name] = exported[name]
            checks.append(assertion(key, exported[name]))
    return dict(matched=matched, missing=missing, functionMacros=sorted(helpers),
                otherExports=sorted(set(exported) - used)), "\n".join(checks) + "\n"


def language_constants(root, table):
    files = read(root / "xlang.package.json")["artifact"]["xlSources"]
    return compare(root.name, table, {p: member(root, p).read_text(encoding="utf8") for p in files})
