"""Collect the generated CSV ABI checks, including typed native handle bindings."""
import argparse
from pathlib import Path
import re


SYMBOL = r"xcsv_[a-z0-9_]+"
TYPED = re.compile(
    rf'^\s*XLIR_NATIVE_ASSERT\(XLIR_NATIVE_IS_FUNCTION\(&({SYMBOL}),\s*(.+)\),'
    r'\s*"declared C function ABI"\);\s*$'
)
LEGACY = re.compile(rf"^extern\s+.*?\b({SYMBOL})\s*\(.*\);\s*$")


def collect(binding, generated):
    names = set(re.findall(rf'extern\s+"({SYMBOL})"', binding))
    if not names:
        raise ValueError("no CSV bindings found")
    declarations = {}
    for source in generated:
        for line in source.splitlines():
            match = TYPED.match(line)
            if match:
                name, signature = match.groups()
                statement = (f'_Static_assert(_Generic(&{name}, {signature}: 1, default: 0), '
                             f'"CSV ABI mismatch for {name}");')
            else:
                match = LEGACY.match(line)
                if not match:
                    continue
                name = match[1]
                statement = line.strip()
            if declarations.setdefault(name, statement) != statement:
                raise ValueError(f"conflicting CSV prototypes for {name}")
    missing = sorted(names - declarations.keys())
    extra = sorted(declarations.keys() - names)
    if missing or extra:
        raise ValueError(f"CSV ABI coverage mismatch, missing {missing}, extra {extra}")
    return [declarations[name] for name in sorted(names)]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binding", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("generated", nargs="+", type=Path)
    args = parser.parse_args()
    checks = collect(args.binding.read_text(encoding="utf-8-sig"),
                     (path.read_text(encoding="utf-8-sig") for path in args.generated))
    header = '#include <stdint.h>\n#include "csv_native.h"\n'
    args.output.write_text(header + "\n".join(checks) + "\n", encoding="utf-8")
    print(f"CSV generated ABI checks: {len(checks)}")


if __name__ == "__main__":
    main()
