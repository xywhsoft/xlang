"""Extract the actual generated CSV ABI assertions for a strict C compile."""
from pathlib import Path
import re
import sys


def main():
    binding, header, output, *modules = map(Path, sys.argv[1:])
    expected = set(re.findall(r'extern "(xcsv_[a-z_]+)"', binding.read_text("utf-8")))
    actual = {}
    pattern = re.compile(
        r'^XLIR_NATIVE_ASSERT\(XLIR_NATIVE_IS_FUNCTION\(&(?P<name>xcsv_[a-z_]+), '
        r'(?P<type>.+)\), "declared C function ABI"\);$', re.MULTILINE
    )
    for module in modules:
        code = module.read_text("utf-8")
        if "#include <csv_resources.h>" not in code:
            raise ValueError(f"CSV resource header was not generated in {module}")
        for match in pattern.finditer(code):
            name, signature = match["name"], match["type"]
            if actual.setdefault(name, signature) != signature:
                raise ValueError(f"Conflicting CSV signatures: {name}")
    if not expected or expected != set(actual):
        raise ValueError(f"CSV ABI: missing {sorted(expected - actual.keys())}, "
                         f"extra {sorted(actual.keys() - expected)}")
    declarations = [f'#include "{header.name}"']
    for name, signature in sorted(actual.items()):
        declarations.append(f'_Static_assert(_Generic(&{name}, {signature}:1, default:0), "{name}");')
    output.write_text("\n".join(declarations) + "\n", encoding="ascii")
    print(f"CSV generated ABI: {len(actual)} signatures")


if __name__ == "__main__":
    main()
