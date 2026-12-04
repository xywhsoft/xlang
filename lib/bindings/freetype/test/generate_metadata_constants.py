"""Generate FreeType driver constants and optional native ABI assertions."""

import argparse
from pathlib import Path
import re


def enum_values(header, name, values):
    body = re.search(r"typedef enum\s+" + name + r"_\s*\{(.*?)\}", header, re.S).group(1)
    body = re.sub(r"/\*.*?\*/", "", body, flags=re.S)
    number = -1
    for item in body.split(","):
        item = item.strip()
        if not item:
            continue
        symbol, separator, value = item.partition("=")
        symbol = symbol.strip()
        value = value.strip()
        if separator:
            number = values[value] if value in values else int(value, 0)
        else:
            number += 1
        values[symbol] = number


def catalogue(directory):
    values = {}
    font = directory / "freetype"
    type1 = (font / "t1tables.h").read_text(encoding="utf-8")
    for enum in ("T1_Blend_Flags", "T1_EncodingType", "PS_Dict_Keys"):
        enum_values(type1, enum, values)
    for alias, target in re.findall(r"^#define\s+(t1_blend_\w+)\s+(T1_BLEND_\w+)", type1, re.M):
        values[alias] = values[target]
    enum_values((font / "ftbdf.h").read_text(encoding="utf-8"), "BDF_PropertyType", values)
    for name, prefix in (("ftwinfnt.h", "FT_WinFNT_ID_"), ("ftgasp.h", "FT_GASP_"),
                         ("freetype.h", "FT_FSTYPE_")):
        text = (font / name).read_text(encoding="utf-8")
        for key, number in re.findall(r"^#define\s+(" + prefix + r"\w+)\s+(-?(?:0x[0-9a-fA-F]+|\d+))", text, re.M):
            values[key] = int(number, 0)
    errors = re.findall(r"FT_(?:NO)?ERRORDEF_\(\s*(\w+),\s*(0x[0-9a-fA-F]+|\d+)",
                        (font / "fterrdef.h").read_text(encoding="utf-8"))
    for key, number in errors:
        values["FT_Err_" + key] = int(number, 0)
    values["FT_Err_Max"] = int(errors[-1][1], 0) + 1
    return values


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("headers", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--assertions", type=Path)
    args = parser.parse_args()
    values = catalogue(args.headers)
    body = ["// Generated from the bundled FreeType headers by test/generate_metadata_constants.py."]
    for key, number in values.items():
        kind = "c_int" if key.startswith(("FT_Err_", "FT_GASP_")) else "c_uint"
        body.append(f"export const {kind} {key} = {number}")
    args.output.write_bytes(("\n".join(body) + "\n").encode("utf-8"))
    if args.assertions:
        assertions = ['#include "freetype_metadata_abi.h"']
        assertions.extend(f'_Static_assert({key} == {number}, "{key}");' for key, number in values.items())
        args.assertions.write_bytes(("\n".join(assertions) + "\n").encode("utf-8"))


if __name__ == "__main__":
    main()
