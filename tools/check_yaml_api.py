"""Inventory public libfyaml declarations and binding references, not semantic coverage."""

import argparse
from collections import Counter, defaultdict
import hashlib
import json
from pathlib import Path
import re


BINDING = Path(__file__).resolve().parents[1] / 'lib/bindings/yaml'
UMBRELLA = '955d8b594786abbc1dcc2a6fd018fbe27f4d4d5c6b0cc379924159e19effbf5b'


def catalog(path):
    data = json.loads(path.read_bytes())
    if data['headers'] != {'libfyaml.h': UMBRELLA}:
        raise ValueError(f'Unexpected libfyaml umbrella header in {path}')
    functions = defaultdict(set)
    for item in data['declarations']:
        if item['kind'] == 'FunctionDecl':
            functions[item['header']].add(item['name'])
    counts = Counter(item['kind'] for item in data['declarations'])
    if sum(map(len, functions.values())) != 513 or counts['FunctionDecl'] != 513:
        raise ValueError(f'Incomplete libfyaml 0.9.6 inventory in {path}. Include --public-root libfyaml.')
    return dict(functions), {'catalogSha256': hashlib.sha256(path.read_bytes()).hexdigest(),
                             'declarations': dict(sorted(counts.items())), 'macros': len(data['macros'])}


def inventory(windows, linux, binding):
    groups, win = catalog(windows)
    other, lin = catalog(linux)
    if groups != other:
        raise ValueError('The Windows and Linux SDK function inventories differ')
    direct = set()
    for file in (binding / 'src').glob('*.xl'):
        direct.update(re.findall(r'^extern "(fy_\w+)"', file.read_text(encoding='utf-8'), re.M))
    native = set()
    for directory in ('include', 'native'):
        for file in (binding / directory).iterdir():
            if file.suffix in ('.c', '.h', '.inc'):
                code = re.sub(r'/\*.*?\*/|//[^\n]*', '', file.read_text(encoding='utf-8'), flags=re.S)
                native.update(re.findall(r'\b(fy_\w+)\b', code))
    names = set.union(*groups.values())
    if direct - names:
        raise ValueError(f'Unrecognized direct libfyaml declarations {sorted(direct - names)}')
    headers = {}
    for header, functions in sorted(groups.items()):
        headers[header] = {
            'declarations': len(functions), 'direct': sorted(functions & direct),
            'nativeOnly': sorted((functions & native) - direct),
            'withoutExplicitReference': sorted(functions - direct - native),
        }
    return {
        'sdk': 'libfyaml 0.9.6', 'win_x64': win, 'linux_x64': lin,
        'publicNames': len(names), 'directNames': len(direct),
        'namesReferenced': len(names & (direct | native)),
        'scope': 'Function declarations including inline helpers. Native token references can include '
                 'declarations, macro arguments or function pointers. An equivalent wrapper may not use '
                 'the exact SDK spelling. No inference of behavior or test coverage.',
        'headers': headers,
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--windows', type=Path, required=True)
    parser.add_argument('--linux', type=Path, required=True)
    parser.add_argument('--binding', type=Path, default=BINDING)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    report = inventory(args.windows, args.linux, args.binding)
    args.output.write_text(json.dumps(report, indent=2, sort_keys=True) + '\n', encoding='utf-8')
    print(f"{report['namesReferenced']}/{report['publicNames']} libfyaml names referenced in binding sources")


if __name__ == '__main__':
    main()
