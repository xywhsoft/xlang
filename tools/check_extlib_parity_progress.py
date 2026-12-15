"""Verify candidate versions and count passing xlang cases in the 15-library progress table."""

import argparse
import json
from pathlib import Path
import re


ROOT = Path(__file__).resolve().parents[1]
PACKAGES = set('yaml leveldb mongodb mysql postgresql rabbitmq rocksdb freetype glad imgui jieba '
               'pdf sciter webview libusb'.split())
PLATFORMS = ('win_x64', 'linux_x64')
ROW = re.compile(r'^\| ([^|]+) \| \[([\d.]+)\]\(\.\./(dev/release-materials/provenance/[\w.-]+\.json)\)'
                 r' \| (\d+) \| (\d+) \|$', re.M)


def xlang_cases(info, name, platform):
    # Historical reports use several schemas. Select the primary suite explicitly
    # so legacy-consumer runs, simulators and other SDK versions cannot inflate it.
    suites = info.get('qualification', info.get('qualifications', info))
    suite = suites[platform]
    for key in ('qualified_receipt', 'real_backend_suite', 'receipt'):
        if isinstance(suite.get(key), dict) and 'results' in suite[key]:
            suite = suite[key]
            break
    if suite.get('package', name) != name:
        raise ValueError(f'{name} {platform} references another package')
    if suite.get('platform') in PLATFORMS and suite['platform'] != platform:
        raise ValueError(f'{name} {platform} references another platform')
    cases = set()
    for record in suite.get('cases', suite.get('results', [])):
        path = record['case']
        if not path.endswith('.xl'):
            continue
        if path in cases:
            raise ValueError(f'Duplicate case for {name} {platform}: {path}')
        if not all(record.get(mode) is True for mode in ('check', 'jit', 'aot')):
            raise ValueError(f'Unqualified case for {name} {platform}: {path}')
        cases.add(path)
    if not cases:
        raise ValueError(f'No xlang cases for {name} {platform}')
    return cases


def verify(root=ROOT):
    text = (root / 'docs/extlib-api-parity.md').read_text(encoding='utf-8')
    progress = text.split('## 上游基线', 1)[0]
    packages = {}
    passed = {platform: set() for platform in PLATFORMS}
    for label, version, path, win, linux in ROW.findall(progress):
        name = label.removeprefix('独立 ').lower()
        if name not in PACKAGES or name in packages:
            raise ValueError(f'Unexpected or duplicate package {label}')
        report = json.loads((root / path).read_text(encoding='utf-8'))
        if 'packages' in report:
            report = report['packages'][name]
        info = report.get(name, report)
        if report.get('package', name) != name or info.get('version', info.get('packageVersion')) != version:
            raise ValueError(f'{name} {version} does not match {path}')
        entry = {'version': version, 'report': path}
        for platform, expected in zip(PLATFORMS, (win, linux)):
            cases = xlang_cases(info, name, platform)
            if len(cases) != int(expected):
                raise ValueError(f'{name} {platform} has {len(cases)} passing cases, table lists {expected}')
            passed[platform].update((name, case) for case in cases)
            entry[platform] = len(cases)
        packages[name] = entry
    if PACKAGES != packages.keys():
        raise ValueError(f'Missing packages: {sorted(PACKAGES - packages.keys())}')
    totals = {key: len(values) for key, values in passed.items()}
    for platform, label in zip(PLATFORMS, ('Windows', 'Linux')):
        if f'{label} x64 有 {totals[platform]} 个' not in progress:
            raise ValueError(f'{label} x64 total must be {totals[platform]}')
    common = passed['win_x64'] & passed['linux_x64']
    specific = {key: [f'{pkg}/{path}' for pkg, path in sorted(items - common)] for key, items in passed.items()}
    return {'candidates': len(packages), 'passingCases': totals, 'commonCases': len(common),
            'uniqueCases': len(set.union(*passed.values())), 'platformOnly': specific, 'packages': packages}


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--json', action='store_true', help='Include individual counts and report paths')
    args = parser.parse_args()
    result = verify()
    if args.json:
        print(json.dumps(result, indent=2))
    else:
        print(f'{result["candidates"]} candidates, {result["uniqueCases"]} distinct xlang cases, '
              f'{result["commonCases"]} shared by both platforms')
        for key, count in result['passingCases'].items():
            print(f'{key}: {count} passed check, JIT and standalone AOT')
