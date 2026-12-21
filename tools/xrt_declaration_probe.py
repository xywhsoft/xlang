"""Compare a locked XRT declaration inventory with an actual C compilation unit."""

import re

from inventory_xrt_extlibs import statements


def single(rows):
    entry, = rows
    return entry["declaration"]


def field_name(field):
    callback = re.search(r"\(\s*\*\s*(\w+)\s*\)", field)
    match = callback or re.search(r"(\w+)(?:\s*\[[^\]]+\])*$", field)
    if not match:
        raise ValueError(f"unsupported field: {field}")
    return match[1]


def field_names(declarations):
    """Enumerate all declarators without splitting callback parameters or bounds."""
    for field in declarations:
        # Anonymous aggregates promote their members into the containing
        # record. A named union instead contributes its single field name.
        anonymous = re.fullmatch(r"(?:union|struct)\s*\{(.*)\}", field, re.S)
        if anonymous:
            body = anonymous[1]
            yield from field_names(body[a:b].strip() for a, b in statements(body, ";"))
            continue
        for left, right in statements(field, ","):
            yield field_name(field[left:right].strip())


def field_layout(declarations, prefix=""):
    """Yield member paths and identify untagged aggregates with a field name."""
    for field in declarations:
        aggregate = re.fullmatch(r"(?:union|struct)\s*\{(.*)\}\s*(\w+)?", field, re.S)
        if aggregate:
            body, name = aggregate.groups()
            nested = prefix
            if name:
                yield prefix + name, True
                nested += name + "."
            yield from field_layout((body[a:b].strip() for a, b in statements(body, ";")), nested)
        else:
            for key in field_names([field]):
                yield prefix + key, False


def constant_check(key, value):
    """Keep the full range of integer constants in the C assertion."""
    if isinstance(value, int):
        if not -(1 << 63) <= value < (1 << 64):
            raise ValueError(f"constant outside 64-bit range: {key}")
        if value >= (1 << 63):
            # Do not let a signed -1 pass as the UINT64_MAX sentinel.
            return f"SAME(({key}) > 0, 1); SAME((unsigned long long){key}, {value}ULL);"
        if value == -(1 << 63):
            return f"SAME((long long){key}, (-9223372036854775807LL - 1));"
    return f"SAME((long long){key}, {value});"


def declaration_probe(data, constants, *, include, api):
    # Compare actual types, not casts or assignments. Keep nested field types
    # intact, changing only the new record's tag and typedef name.
    lines = [include, '#include <stddef.h>',
             '#define TYPE(a,b) _Static_assert(__builtin_types_compatible_p(a,b), #a)',
             '#define SAME(a,b) _Static_assert((a)==(b), #a)']
    for name, rows in data["functions"].items():
        prefix, signature = single(rows).split(maxsplit=1)
        if prefix != api:
            raise ValueError(f"unexpected API marker {prefix} for {name}")
        renamed, count = re.subn(rf"\b{name}(?=\s*\()", "expected_" + name, signature)
        if count != 1:
            raise ValueError(f"unsupported declaration for {name}")
        lines.append("extern " + renamed)
        lines.append(f"TYPE(__typeof__(&{name}), __typeof__(&expected_{name}));")
    for section in ("aliases", "callbacks"):
        for name, rows in data[section].items():
            # A forward declaration has the same tag as the typedef.
            if section == "aliases" and len(rows) == 2:
                tag, alias = rows
                match = re.fullmatch(rf"(struct|union)\s+{name};", tag["declaration"])
                if (not match or tag["guards"] != alias["guards"] or not re.fullmatch(
                        rf"typedef\s+{match[1]}\s+{name}\s+{name};", alias["declaration"])):
                    raise ValueError(f"ambiguous forward declaration for {name}")
                # The declaration and typedef must denote the very same tag.
                lines.append(f"TYPE({tag['declaration'][:-1]}, {name});")
                continue
            old = single(rows)
            if name in data["records"] and re.fullmatch(rf"(?:struct|union)\s+{name};", old):
                # A tag-only declaration such as "struct result;" introduces
                # no typedef. The later definition supplies the public alias.
                lines.append(f"TYPE({old[:-1]}, {name});")
                continue
            pos = old.rindex(name)
            prefix = "expected_alias_" if name in data["records"] else "expected_"
            lines.append(old[:pos] + prefix + old[pos:])
            lines.append(f"TYPE({name}, {prefix}{name});")
    for name, rows in data["macros"].items():
        directive, key, value = single(rows).split(maxsplit=2)
        if (directive, key) != ("define", name):
            raise ValueError(f"unsupported macro {name}")
        if value.startswith('"'):
            # Compare the entire literal, including embedded NULs and its terminator.
            lines.append(f"SAME(sizeof({name}), sizeof({value}));")
            lines.append(f"SAME(__builtin_memcmp({name}, {value}, sizeof({value})), 0);")
        else:
            lines.append(f"SAME({name}, ({value}));")
        lines.append(f"TYPE(__typeof__({name}), __typeof__({value}));")
    for name, rows in data["records"].items():
        record, = rows
        expected = "expected_" + name
        definition = record["declaration"]
        anonymous = record["kind"] == "enum" and name.startswith("anonymous@")
        if anonymous:
            # There is no tag or typedef whose alignment can be queried.
            # Verify the exposed integer constants individually instead.
            if not re.match(r"enum\s*\{", definition):
                raise ValueError(f"unexpected anonymous declaration for {name}")
        elif definition.startswith("typedef "):
            # A self-referential field must still point at the original
            # public tag. Renaming it would change the field's pointer type.
            head, body = definition.split("{", 1)
            fields, tail = body.rsplit("}", 1)
            head = re.sub(rf"\b{name}\b", expected, head)
            tail = re.sub(rf"\b{name}\b", expected, tail)
            definition = head + "{" + fields + "}" + tail
        else:
            # A separately declared recursive struct keeps pointers to the
            # original typedef. Only rename the tag of this layout witness.
            if name not in data["aliases"] or not definition.startswith(f"struct {name} "):
                raise ValueError(f"unsupported standalone definition for {name}")
            definition = "typedef " + definition.replace("struct " + name, "struct " + expected, 1)
            definition = definition.removesuffix(";") + f" {expected};"
        if record["kind"] == "enum":
            members = [key for key, entries in data["enumerators"].items() if entries[0]["owner"] == name]
            for key in members:
                definition = re.sub(rf"\b{key}\b", "expected_" + key, definition)
            lines.append(definition)
            for key in members:
                lines.append(f"SAME((long long){key}, (long long)expected_{key});")
                if anonymous:
                    lines.append(f"TYPE(__typeof__({key}), __typeof__(expected_{key}));")
                if key in constants:
                    lines.append(constant_check(key, constants[key]))
        else:
            lines.append(definition)
            for key, aggregate in field_layout(record["fieldDeclarations"]):
                lines.append(f"SAME(offsetof({name}, {key}), offsetof({expected}, {key}));")
                actual = f"(({name}*)0)->{key}"
                witness = f"(({expected}*)0)->{key}"
                if aggregate:
                    # Separate definitions of an untagged struct or union give
                    # distinct C types. Compare its kind, layout and every leaf.
                    for op in ("__builtin_classify_type", "sizeof"):
                        lines.append(f"SAME({op}({actual}), {op}({witness}));")
                    lines.append(f"SAME(_Alignof(__typeof__({actual})), _Alignof(__typeof__({witness})));")
                else:
                    lines.append(f"TYPE(__typeof__({actual}), __typeof__({witness}));")
        if anonymous:
            continue
        lines.append(f"SAME(sizeof({name}), sizeof({expected}));")
        lines.append(f"SAME(_Alignof({name}), _Alignof({expected}));")
    # Also check constants inherited from dependencies.
    for key in sorted(constants.keys() - data["enumerators"].keys()):
        lines.append(constant_check(key, constants[key]))
    return "\n".join(lines) + "\n"
