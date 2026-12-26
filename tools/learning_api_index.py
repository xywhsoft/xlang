"""Find calls in learning examples using xl's semantic index and the IDE's public names."""

import argparse
from collections import defaultdict
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys

from check_learning_examples import ROOT, SOURCE, TRACKS, load_catalog
from runtime_layout import runtime_directory


def public_names(catalog):
    """Group overloads by public name. Preserve the module of each extension type."""
    if catalog.get('format') != 'xlang-command-catalog-1':
        raise ValueError('Expected an xlang command catalog')
    groups = defaultdict(set)
    receivers = {}
    for entry in catalog['entries']:
        category, kind, name = entry['category'], entry['kind'], entry['name']
        if category not in ('standard', 'extension'):
            continue
        # The IDE stores mutable fields such as TemplateRenderOptions.escapeHtml
        # alongside methods. Getters and generic functions have callable signatures.
        if kind == 'method' and entry.get('signature', '').startswith(name + ' as '):
            kind = 'field'
        if kind in ('function', 'method', 'field'):
            groups[category + '.' + kind].add(name)
        if kind == 'type':
            # Imported class names include a flattened module path in the compiler.
            key = name if category == 'standard' else '__xl6_import_' + name.replace('.', '_')
            if receivers.setdefault(key, name) != name:
                receivers[key] = None
    return groups, receivers


def references(result, source, names):
    """Map checked calls, property reads and field accesses in the entry file only."""
    index = result['semanticIndex']
    if not (result['ok'] and index['complete'] and index['offsetEncoding'] == 'utf-8-after-bom'):
        raise ValueError('Missing complete UTF-8 semantic index')
    files = result['sourceReport']['files']
    source_id = next((i for i, f in enumerate(files, 1) if Path(f['path']) == source), None)
    if not source_id:
        raise ValueError('Entry file missing in source report')
    data = source.read_bytes()
    expected = files[source_id - 1].get('rawSha256')
    if expected and hashlib.sha256(data).hexdigest() != expected:
        raise ValueError('Lesson changed during checking')
    text = data.removeprefix(b'\xef\xbb\xbf')
    nodes = [node for node in index['nodes'] if node['sourceId'] == source_id]
    children = defaultdict(list)
    for node in nodes:
        children[node['parent']].append(node)
    groups, receivers = names

    def owner_of(value):
        canonical = (value.get('type') or {}).get('canonical') or ''
        match = re.fullmatch(r'__class_handle<([^<>]+)(?:<.*>)?>\??', canonical)
        return receivers.get(match[1]) if match else None

    hits = set()
    for node in nodes:
        # A member in the first position of a call names a method. A resolved
        # member outside a call may be a getter, e.g. validator.total.
        if node['kind'] == 'call' and children[node['id']]:
            target = children[node['id']][0]
            if target['kind'] == 'generic_instant':
                target = children[target['id']][0]
        elif node['kind'] == 'member':
            target = node
        else:
            continue
        span = target.get('range')
        if not span:
            continue
        spelling = text[span['startOffset']:span['endOffset']].decode('utf-8')
        spelling = re.sub(r'\s+', '', spelling)
        symbol = target.get('text') or ''
        owner = None
        if target['kind'] == 'name' and (target.get('type') or {}).get('canonical') == 'type':
            # Buffer(16) and FixedStack::<int>(3) call create. A factory
            # returning the same handle has a function target, not a type.
            owner = owner_of(node)
            if not owner or not node.get('targetSymbolId') or receivers.get(symbol) != owner:
                continue
            symbol = 'create'
        elif target['kind'] == 'member' and children[target['id']]:
            receiver = children[target['id']][0]
            owner = owner_of(receiver)
            if (receiver['kind'] == 'name' and (receiver.get('type') or {}).get('canonical') == 'type'
                    and node['kind'] == 'call' and node.get('targetSymbolId')):
                # Static calls such as Buffer.fromHex use a type as the receiver.
                owner = receivers.get(receiver.get('text'))
            if not owner:
                continue
        if owner:
            name = owner + '.' + symbol
            category = 'extension' if '.' in owner else 'standard'
            group = category + '.method'
            if node['kind'] == 'member':
                # Direct field reads and writes have no targetSymbolId. Require a
                # catalog field on the checked receiver before counting either.
                if name in groups.get(category + '.field', ()):
                    group = category + '.field'
                elif not node.get('targetSymbolId'):
                    continue
        elif target['kind'] == 'name' and symbol.startswith('__xl_std_'):
            group, name = 'standard.function', spelling
        elif target['kind'] == 'name' and symbol.startswith('__xl6_import_'):
            group, name = 'extension.function', spelling
        else:
            continue
        if name in groups.get(group, ()):
            hits.add((group, name, span['startLine']))
    return sorted(hits)


def inspect_lesson(runtime, lesson, names, package_root):
    source = SOURCE / lesson['path']
    compiler = runtime / ('xl.exe' if os.name == 'nt' else 'xl')
    packages = source.parent / 'packages' if 'examplePackage' in lesson else package_root
    result = subprocess.run(
        [compiler, 'check', source, '--json', '--semantic-index'],
        env=dict(os.environ, XLANG_PACKAGE_PATH=str(packages)),
        capture_output=True, timeout=180,
    )
    if result.returncode:
        diagnostic = (result.stderr or result.stdout).decode('utf-8', errors='replace')
        if result.stdout and not result.stderr:
            try:
                messages = json.loads(result.stdout).get('diagnostics', [])
                diagnostic = '\n'.join(item['message'] for item in messages) or diagnostic
            except (KeyError, ValueError):
                pass
        raise ValueError(diagnostic.strip()[:500] or f'xl exited with {result.returncode}')
    return references(json.loads(result.stdout), source, names)


def build_index(runtime, lessons, catalog, *, package_root=None):
    names = public_names(catalog)
    platform = 'win_x64' if os.name == 'nt' else 'linux_x64'
    report = dict(platform=platform, checked=[], otherPlatform=[], errors={}, groups={})
    if package_root:
        report['packageRoot'] = str(package_root)
    hits = defaultdict(lambda: defaultdict(list))
    for lesson in lessons:
        path = lesson['path']
        if platform not in lesson.get('platforms', [platform]):
            report['otherPlatform'].append(path)
            continue
        try:
            locations = inspect_lesson(runtime, lesson, names, package_root or runtime / 'extlibs')
        except (OSError, ValueError, subprocess.TimeoutExpired) as error:
            report['errors'][path] = str(error)
            print(f'UNINDEXED {path}: {error}', file=sys.stderr)
            continue
        report['checked'].append(path)
        for group, name, line in locations:
            hits[group][name].append(f'{path}:{line}')

    for key, public in sorted(names[0].items()):
        found = dict(sorted(hits[key].items()))
        report['groups'][key] = dict(found=found, unmatched=sorted(public - found.keys()))
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--runtime', type=Path)
    parser.add_argument('--package-root', type=Path, help='Extension root (default: runtime/extlibs)')
    parser.add_argument('--catalog', type=Path, help='IDE commands.json (defaults to runtime/data)')
    parser.add_argument('--chapter', action='extend', nargs='+', default=[], metavar='TRACK/CHAPTER')
    parser.add_argument('--track', choices=TRACKS, action='append')
    parser.add_argument('--report', type=Path, required=True)
    args = parser.parse_args()
    runtime = (args.runtime or runtime_directory(ROOT)).resolve(strict=True)
    catalog = args.catalog or runtime / 'data/commands.json'
    lessons = [item for item in load_catalog(args.chapter)
               if not args.track or item['path'].split('/')[0] in args.track]
    if not lessons:
        parser.error('No lessons match the requested scope')
    if args.package_root and not args.package_root.is_dir():
        parser.error(f'Not a package directory: {args.package_root}')
    report = build_index(runtime, lessons, json.loads(catalog.read_text(encoding='utf-8')),
                         package_root=args.package_root.resolve() if args.package_root else None)
    args.report.parent.mkdir(parents=True, exist_ok=True)
    args.report.write_text(json.dumps(report, indent=2, ensure_ascii=False) + '\n', encoding='utf-8')
    print(f"{len(report['checked'])} indexed, {len(report['otherPlatform'])} for other platforms, "
          f"{len(report['errors'])} errors")
    for group, data in report['groups'].items():
        count = len(data['found'])
        print(f"{group}: {count}/{count + len(data['unmatched'])} names referenced")
    return 0 if report['checked'] and not report['errors'] else 1


if __name__ == '__main__':
    raise SystemExit(main())
