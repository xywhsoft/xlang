"""Check the libfyaml function map, optionally against SDK catalogs and per-package receipts."""

import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
import re

from check_yaml_api import BINDING, catalog


MAPPING = BINDING.parents[2] / 'docs/extlib-yaml-api.md'
FUNCTIONS_SHA256 = '65cae9ceee8573408d83f84d0946442ab1c0ce449a6eab680bbdffa761797456'
UNBOUND = {'缺口', '无行为'}
BOUND = {'对应', '适配', '受限'}


def digest(data):
    return hashlib.sha256(data).hexdigest()


def api_names(binding):
    names = set()
    for path in (binding / 'src').glob('*.xl'):
        owner = ''
        for line in path.read_text(encoding='utf-8').splitlines():
            if line == 'end':
                owner = ''
            declared = re.match(r'^export class (\w+)', line)
            if declared:
                owner = declared[1] + '.'
            prefix = r'    (?:static )?' if owner else 'export '
            method = re.match(prefix + r'func ([a-zA-Z]\w*)\(', line)
            if method:
                names.add(owner + method[1])
    return names


def review(mapping, binding):
    api = api_names(binding)
    names, methods, tests = set(), set(), set()
    counts, totals = Counter(dict.fromkeys(sorted(BOUND | UNBOUND), 0)), {}
    groups = 0
    for line, text in enumerate(mapping.read_text(encoding='utf-8').splitlines(), 1):
        if not text.startswith('| '):
            continue
        cells = [v.strip() for v in text.split('|')[1:-1]]
        if len(cells) == 3 and cells[0] in BOUND | UNBOUND:
            totals[cells[0]] = int(cells[1])
            continue
        if not text.startswith('| `fy_'):
            continue
        if len(cells) != 5:
            raise ValueError(f'Bad map row at line {line}')
        sdk, entry, status, references, note = cells
        functions = re.findall(r'`(fy_\w+)`', sdk)
        anchors = re.findall(r'`([\w.]+)`', entry)
        links = re.findall(r'\[(\w+)\]\(\.\./lib/bindings/yaml/(test/\w+\.(?:xl|c))\)', references)
        if not functions or not note or status not in BOUND | UNBOUND:
            raise ValueError(f'Invalid YAML group at line {line}')
        if status in UNBOUND:
            if entry != '—' or references != '—':
                raise ValueError(f'Unexpected entry in unbound group at line {line}')
        elif not anchors or not links:
            raise ValueError(f'Missing YAML entry or tests at line {line}')
        if not set(anchors) <= api:
            raise ValueError(f'Unknown public entries at line {line}: {sorted(set(anchors) - api)}')
        calls = set()
        for label, relative in links:
            path = binding / relative
            if path.stem != label or not path.is_file():
                raise ValueError(f'Invalid test reference at line {line}: {label}')
            tests.add(relative)
            if relative.endswith('.xl'):
                source = re.sub(r'//[^\n]*|"(?:\\.|[^"\\])*"', '', path.read_text(encoding='utf-8'))
                calls.update(re.findall(r'\b(\w+)\s*\(', source))
        for anchor in anchors:
            if anchor.split('.')[-1] not in calls:
                raise ValueError(f'No call named {anchor} in tests at line {line}')
        for name in functions:
            if name in names:
                raise ValueError(f'Duplicate YAML mapping for {name}')
            names.add(name)
        methods.update(anchors)
        counts[status] += len(functions)
        groups += 1
    if digest(('\n'.join(sorted(names)) + '\n').encode()) != FUNCTIONS_SHA256:
        raise ValueError('Function names differ from the pinned libfyaml 0.9.6 list')
    if counts != totals:
        raise ValueError(f'Mapping summary differs from actual counts {counts}')
    return names, methods, tests, counts, groups


def check_catalogs(windows, linux, names):
    def declarations(path):
        catalog(path)  # Also check the SDK umbrella and declaration counts.
        return {row['name']: (row['header'], row['type'])
                for row in json.loads(path.read_bytes())['declarations'] if row['kind'] == 'FunctionDecl'}

    win, lin = declarations(windows), declarations(linux)
    if set(win) != names or set(lin) != names:
        raise ValueError('YAML catalog differs from the mapped names')
    differences = 0
    for name, (header, signature) in win.items():
        if win[name] == lin[name]:
            continue
        # The C parameter adjusts to a pointer to the first array element on Linux.
        if lin[name] != (header, signature.replace('va_list', 'struct __va_list_tag *')):
            raise ValueError(f'Unexpected cross-platform signature difference for {name}')
        differences += 1
    return differences


def check_receipt(receipt, binding, tests, runtime_dir=None):
    data = json.loads(receipt.read_bytes())
    if data['package'] != 'yaml' or data['platform'] not in ('win_x64', 'linux_x64'):
        raise ValueError(f'Unexpected package or target in {receipt}')
    if runtime_dir is not None:
        names = (('xl.exe', 'xl.dll', 'xlc.dll') if data['platform'] == 'win_x64'
                 else ('xl', 'libxl.so', 'libxlc.so'))
        actual = data.get('runtime_sha256', {})
        if set(actual) != set(names):
            raise ValueError(f'Expected exactly {", ".join(names)} in runtime hashes for {receipt}')
        for name in names:
            path = runtime_dir / name
            if not path.is_file() or digest(path.read_bytes()) != actual[name]:
                raise ValueError(f'Missing or changed YAML test runtime file {name}')
    results = {row['case']: row for row in data['results']}
    files = data['source_sha256'] | data['native_test_sha256']
    for folder in ('src', 'native', 'include'):
        for path in (binding / folder).iterdir():
            if path.is_file() and files.get(path.relative_to(binding).as_posix()) != digest(path.read_bytes()):
                raise ValueError(f'Stale YAML binding file {path.name}')
    for relative in sorted(tests):
        if files.get(relative) != digest((binding / relative).read_bytes()):
            raise ValueError(f'Stale YAML test {relative}')
        fields = ('check', 'jit', 'aot') if relative.endswith('.xl') else ('bridge_allocation_faults',)
        if not all(results.get(relative, {}).get(k) is True for k in fields):
            raise ValueError(f'Incomplete test result for {relative}')
    return data['platform'], data['packageVersion']


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--mapping', type=Path, default=MAPPING)
    parser.add_argument('--binding', type=Path, default=BINDING)
    parser.add_argument('--windows', type=Path)
    parser.add_argument('--linux', type=Path)
    parser.add_argument('--receipt', action='append', type=Path, default=[])
    parser.add_argument('--runtime-dir', type=Path, help='Verify the CLI and both runtime libraries for each receipt')
    args = parser.parse_args()
    if args.runtime_dir and not args.receipt:
        parser.error('--runtime-dir requires a receipt')
    if bool(args.windows) != bool(args.linux):
        parser.error('Provide both --windows and --linux')
    names, methods, tests, counts, groups = review(args.mapping, args.binding)
    print(f'{len(names)} YAML declarations in {groups} groups, {len(methods)} entries, {len(tests)} test files')
    print(dict(counts))
    if args.windows:
        n = check_catalogs(args.windows, args.linux, names)
        print(f'Matched Windows and Linux signatures with {n} va_list differences')
    for receipt in args.receipt:
        platform, version = check_receipt(receipt, args.binding, tests, args.runtime_dir)
        print(f'{platform} YAML {version} passed the linked tests with matching sources')


if __name__ == '__main__':
    main()
