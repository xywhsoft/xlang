"""Check the public libpq enum members and object-like value macros against xlang."""

import argparse
import json
from pathlib import Path
import re
import subprocess
import tempfile


HEADERS = ('libpq-fe.h', 'libpq-events.h', 'postgres_ext.h', 'libpq/libpq-fs.h')


def inventory(include):
    enums, macros = {}, set()
    for name in HEADERS:
        text = re.sub(r'/\*.*?\*/', '', (include / name).read_text(encoding='utf-8'), flags=re.S)
        for body, enum in re.findall(r'typedef\s+enum\s*\{([^{}]+)\}\s*(\w+)', text):
            members = [part.strip().split('=')[0].strip() for part in body.split(',') if part.strip()]
            if not members or any(not re.fullmatch(r'\w+', member) for member in members):
                raise ValueError(f'Unexpected declaration in {enum}')
            enums[enum] = members
        macros.update(re.findall(r'^#define[ \t]+(\w+)[ \t]+\S', text, re.M))
        # libpq defines PQ_SOCKTYPE temporarily for an OAuth callback, then undefines it.
        macros.difference_update(re.findall(r'^#undef[ \t]+(\w+)', text, re.M))
    return enums, sorted(macros)


def check(package):
    include = package / 'include'
    enums, macros = inventory(include)
    names = sorted(set(macros).union(*enums.values()))
    values = {}
    for file in (package / 'src').glob('*.xl'):
        for name, value in re.findall(r'^export const \w+ (\w+) = (.+)$', file.read_text(encoding='utf-8'), re.M):
            if name in values:
                raise ValueError(f'Duplicate constant {name}')
            values[name] = value
    missing = set(names) - values.keys()
    if missing:
        raise ValueError(f'Missing constants {sorted(missing)}')
    code = ['#include <limits.h>', '#include <string.h>', '#include <stdint.h>']
    code.extend(f'#include <{name}>' for name in HEADERS)
    for enum in enums:
        code.append(f'_Static_assert(sizeof({enum}) == sizeof(int), "{enum}");')
    for name in names:
        if name != 'PQnoPasswordSupplied':
            expected = int(values[name], 0)
            code.append(f'_Static_assert(({name}) == {expected}LL, "{name}");')
    message = json.dumps(json.loads(values['PQnoPasswordSupplied']))
    code.append(f'int main(void) {{ return strcmp(PQnoPasswordSupplied, {message}) != 0; }}')
    with tempfile.TemporaryDirectory() as root:
        source, exe = Path(root) / 'constants.c', Path(root) / 'constants.exe'
        source.write_text('\n'.join(code) + '\n', encoding='utf-8')
        subprocess.run(['gcc', '-std=c11', '-Wall', '-Wextra', '-Werror', '-isystem',
                        include, source, '-o', exe], check=True, timeout=90)
        subprocess.run([exe], check=True, timeout=30)
    return {'enums': enums, 'value_macros': macros, 'verified': len(names)}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--package-root', required=True, type=Path)
    parser.add_argument('--output', type=Path)
    args = parser.parse_args()
    report = check(args.package_root.resolve() / 'postgresql')
    if args.output:
        args.output.write_text(json.dumps(report, indent=2) + '\n', encoding='utf-8')
    print(f"Verified {report['verified']} public libpq constants")


if __name__ == '__main__':
    main()
