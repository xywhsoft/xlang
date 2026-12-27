#!/usr/bin/env python3
"""Check the Windows example index against the latest combined candidate receipt."""

import argparse
import hashlib
import json
from pathlib import Path
import re
from collections import Counter

if __package__:
    from .libusb_storage_evidence import INQUIRY_SOURCE, verify_inquiry
else:
    from libusb_storage_evidence import INQUIRY_SOURCE, verify_inquiry


ROOT = Path(__file__).resolve().parents[1]
LABELS = {
    'yaml': 'YAML', 'leveldb': 'LevelDB', 'mongodb': 'MongoDB', 'mysql': 'MySQL',
    'postgresql': 'PostgreSQL', 'rabbitmq': 'RabbitMQ', 'rocksdb': 'RocksDB',
    'freetype': 'FreeType', 'glad': 'GLAD', 'imgui': 'ImGui', 'jieba': 'Jieba',
    'pdf': 'PDFio', 'sciter': 'Sciter', 'webview': '独立 WebView', 'libusb': 'libusb',
}
KINDS = ('合并目录离线运行', '逐包运行', '模拟设备', '仅验证启动')
REPORT = re.compile(r'^\[第[^]]+ Windows 合并目录复测\]\(\.\./'
                    r'(dev/release-materials/provenance/extlib-api-parity-windows-examples-\d{8}-\d+\.json)\)', re.M)
SOURCE = re.compile(r'([a-z]+)/examples/([A-Za-z0-9_]+)\.xl')
GUIDE_ROW = re.compile(r'^\| ([^|]+) ([\d.]+) \| \[.*?\]\(\.\./(lib/bindings/[^)]+)\) \|', re.M)


def require(condition, message):
    if not condition:
        raise ValueError(message)


def unique(items):
    result = {}
    for key, value in items:
        require(key not in result, f'Duplicate JSON key {key}')
        result[key] = value
    return result


def passed(record, keys=('check', 'jit', 'aot')):
    return all(record.get(key) is True for key in keys)


def classify(report):
    """Return one entry per package and path, keeping device simulations separate."""
    require(report['platform'] == 'win_x64', 'Expected a Windows receipt')
    regular = report['individualWindowsSuites']
    simulated = report['additionalSimulatedDeviceExamples']
    inquiry = simulated.get('storageInquiry')
    startup = report['windowsStorageGuard' if inquiry is not None else 'windowsStartupOnly']
    packages = regular['packages']
    require(packages.keys() == LABELS.keys(), 'Unexpected package set')
    require(all(map(passed, (regular, simulated, startup))), 'Missing check, JIT or AOT results')
    require(sum(p['suiteCases'] for p in packages.values()) == regular['casesIncludingTests'],
            'Individual suite count mismatch')
    rows = {}

    def add(path, kind):
        match = SOURCE.fullmatch(path)
        require(match and match[1] in LABELS, f'Invalid example path {path}')
        require(path not in rows, f'Overlapping examples {path}')
        name, example = match.groups()
        folder = 'kv_native' if name in ('leveldb', 'rocksdb') else name
        suffix = '.in' if folder == 'kv_native' and example == 'basic' else ''
        rows[path] = (name, example, kind, f'lib/bindings/{folder}/examples/{example}.xl{suffix}')

    for name, package in packages.items():
        require(re.fullmatch(r'\d+\.\d+\.\d+', package['version']), f'Invalid version for {name}')
        require(len(package['examples']) <= package['suiteCases'], f'Invalid suite size for {name}')
        for example in package['examples']:
            path = f'{name}/{example}'
            add(path, 0 if path in report['offline'] else 1)
    require(len(rows) == regular['examples'], 'Individual example count mismatch')
    for path, run in report['offline'].items():
        require(path in rows and passed(run, ('jit', 'aot')), f'Unverified offline example {path}')
    require(simulated['library'] == 'libusb', 'Unexpected simulator package')
    for path in simulated['examples']:
        require(path.startswith('libusb/'), f'Unexpected simulated device case {path}')
        add(path, 2)
    require(startup['source'] == 'libusb/' + INQUIRY_SOURCE, 'Unexpected startup case')
    if inquiry is None:
        add(startup['source'], 3)
    else:
        require('windowsStartupOnly' not in report, 'Ambiguous USB storage classification')
        verify_inquiry(inquiry, startup['sha256'])
        require(startup['source'] in simulated['examples'], 'Missing simulated USB storage example')
    require(len(rows) == report['checkedExamples'], 'Combined example count mismatch')
    return rows


def render(root, report_path, report, guide):
    rows = classify(report)
    packages = report['individualWindowsSuites']['packages']
    offline = Counter(name for name, _, kind, _ in rows.values() if kind == 0)
    totals = Counter(kind for _, _, kind, _ in rows.values())
    sources = set()
    for name, _, _, path in rows.values():
        require((root / path).is_file(), f'Missing source {path}')
        sources.add((LABELS[name], packages[name]['version'], path))
    entries = GUIDE_ROW.findall(guide)
    require({label for label, _, _ in entries} == set(LABELS.values()), 'Incomplete guide package list')
    for row in entries:
        require(row in sources, f'Guide example or version missing in receipt {row}')

    guide, count = re.subn(r'\d+ 个库的 \d+ 个离线范例', f'{len(offline)} 个库的 {totals[0]} 个离线范例', guide)
    require(count == 1, 'Missing offline summary in the guide')
    labels = re.findall(r'^\| ([^|]+) \| \d+ \|', guide, re.M)
    require(sorted(labels) == sorted(LABELS[name] for name in offline),
            'Offline table package list differs from receipt')
    for name, amount in offline.items():
        label = LABELS[name]
        guide, count = re.subn(rf'^\| {re.escape(label)} \| \d+ \|', f'| {label} | {amount} |',
                               guide, flags=re.M)
        require(count == 1, f'Missing or duplicate offline row for {label}')

    device_summary = f'{totals[2]} 个使用模拟设备'
    if totals[3]:
        device_summary += f'，{totals[3]} 个只检查启动后提示退出'
    lines = ['# 十五个扩展库的范例索引', '',
             f'[Windows x64 合并目录记录](../{report_path})覆盖 {len(rows)} 个范例。'
             f'其中 {totals[0]} 个在合并目录中离线运行，另有 {totals[1]} 个在各自的包中运行，'
             f'{device_summary}。', '',
             '按包名和范例名查找源码。[运行指南](extlib-examples.md)说明如何准备候选目录与测试环境。'
             'Linux 版本和验收范围见[双平台进度](extlib-api-parity.md)。', '',
             '在[配置好候选目录](extlib-examples.md#先跑离线范例)后，可按下列命令运行单个离线范例。'
             '以 `yaml/region` 为例，斜杠前是包名，后面是本页列出的范例名。', '',
             '```powershell',
             'python tools/check_extlib_examples.py --cli $xl --package-root $packages --example yaml/region --run-offline',
             '```', '',
             '对其余范例省略 `--run-offline` 即可只做静态检查。实际运行前请确认隔离的服务、图形环境或设备夹具。'
             '模拟设备的结果不代表实体硬件已通过验收。LevelDB 和 RocksDB 的 `basic` 由同一份源码模板生成。', '',
             ' | '.join(f'[{label}](#{label.lower().replace(" ", "-")})' for label in LABELS.values())]
    for name, label in LABELS.items():
        examples = [entry for _, entry in sorted(rows.items()) if entry[0] == name]
        lines.extend(['', f'## {label}', '', f'版本 {packages[name]["version"]}，共 {len(examples)} 个范例。'])
        for kind, heading in enumerate(KINDS):
            links = [f'[{example}](../{path})' for _, example, group, path in examples if group == kind]
            if links:
                lines.extend(['', f'**{heading}（{len(links)}）**', '', '、'.join(links)])
    lines.extend(['', '使用 `python tools/check_extlib_example_index.py` 复核清单。'
                  '更换候选记录后加 `--write` 更新本页和运行指南中的离线统计。'])
    return guide, '\n'.join(lines) + '\n'


def package_files(folder):
    """Hash all shipped bytes, including files not used by the offline runner."""
    result = {}

    def is_link(path):
        return path.is_symlink() or (hasattr(path, 'is_junction') and path.is_junction())

    def walk(directory):
        for path in directory.iterdir():
            require(not is_link(path), f'Unexpected link in candidate package: {path}')
            if path.is_dir():
                walk(path)
            else:
                require(path.is_file(), f'Unexpected entry in candidate package: {path}')
                digest = hashlib.sha256()
                with path.open('rb') as stream:
                    for block in iter(lambda: stream.read(1024 * 1024), b''):
                        digest.update(block)
                result[path.relative_to(folder).as_posix()] = digest.hexdigest()

    require(folder.is_dir() and not is_link(folder),
            f'Expected a candidate package directory: {folder}')
    walk(folder)
    return result


def tree_hash(files):
    encoded = json.dumps(files, sort_keys=True, separators=(',', ':'), ensure_ascii=True)
    return hashlib.sha256(encoded.encode('utf-8')).hexdigest()


def verify_tree(folder, record):
    files = package_files(folder)
    require(files.get('xlang.package.json') == record['manifest'], f'Manifest mismatch in {folder}')
    require(len(files) == record['treeFiles'] and tree_hash(files) == record['treeSha256'],
            f'Candidate files differ from the verified package in {folder}')


def verify(root=ROOT, write=False, package_root=None):
    docs = root / 'docs'
    progress = (docs / 'extlib-api-parity.md').read_text(encoding='utf-8')
    match = REPORT.search(progress)
    require(match, 'No combined Windows receipt in progress document')
    report = json.loads((root / match[1]).read_bytes(), object_pairs_hook=unique)
    guide = docs / 'extlib-examples.md'
    text, index = render(root, match[1], report, guide.read_text(encoding='utf-8'))
    if package_root is not None:
        for name, record in report['individualWindowsSuites']['packages'].items():
            verify_tree(package_root / name, record)
    for target, expected in ((guide, text), (docs / 'extlib-example-index.md', index)):
        if not target.exists() or target.read_text(encoding='utf-8') != expected:
            require(write, f'Stale {target.name}. Rebuild with --write')
            target.write_text(expected, encoding='utf-8', newline='\n')
    return report['checkedExamples'], len(report['offline'])


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--write', action='store_true', help='Update index and offline counts in the guide')
    parser.add_argument('--package-root', type=Path,
                        help='Also verify the 15 package trees against the latest Windows receipt')
    args = parser.parse_args()
    total, offline = verify(write=args.write, package_root=args.package_root)
    if args.package_root is not None:
        print(f'All {len(LABELS)} package trees match the Windows receipt')
    print(f'Windows example index verified for {total} examples including {offline} offline runs')
