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
from urllib.parse import quote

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


def markdown_index(report, lessons, destination):
    """Link each public name to up to three short examples, once per source."""
    by_path = {item['path']: item for item in lessons}
    sizes = {}
    labels = {'standard': '标准库', 'extension': '扩展库',
              'function': '函数', 'method': '方法和属性', 'field': '字段'}
    lines = ['# 按 API 查找范例', '',
             f"平台 `{report['platform']}`，已索引 {len(report['checked'])} 课，"
             f"其他平台 {len(report['otherPlatform'])} 课，未能索引 {len(report['errors'])} 课。", '',
             '搜索名称后打开课程链接。每个名称最多列出三课，优先选同类库中较短的例子。'
             '数字标明该课第一次使用这个名称的源码行。', '',
             '同名重载合并统计。索引只记录入口源码中识别出的用法，'
             '无法据此判断每个分支是否执行过。未列出的名称也可能出现在未能索引的课程中。', '']

    def short_example(path):
        if path not in sizes:
            sizes[path] = (SOURCE / path).stat().st_size
        return sizes[path], path

    def lesson_link(path, number=None):
        source = SOURCE / path
        try:
            relative = Path(os.path.relpath(source, destination.parent)).as_posix()
            href = quote(relative, safe='/')
        except ValueError:  # Different Windows drives cannot share a relative path.
            href = source.resolve().as_uri()
        title = ' '.join(by_path[path]['title'].split())
        title = re.sub(r'([\\\[\]|])', r'\\\1', title)
        if number is None:
            return f'[{title}]({href})'
        return f'[{title}（第 {number} 行）]({href}#L{number})'

    for key, data in sorted(report['groups'].items()):
        if not data['found']:
            continue
        library, kind = key.split('.')
        lines.extend([f"## {labels[library]}{labels[kind]}", '',
                      '| API | 推荐范例 |', '| --- | --- |'])
        for name, locations in sorted(data['found'].items()):
            first = {}
            for location in locations:
                path, number = location.rsplit(':', 1)
                line = int(number)
                first[path] = min(line, first.get(path, line))
            track = 'stdlib/' if library == 'standard' else 'extlibs/'
            selected = sorted(first, key=lambda p: (not p.startswith(track), short_example(p)))[:3]
            links = '、'.join(lesson_link(path, first[path]) for path in selected)
            lines.append(f'| `{name}` | {links} |')
        lines.append('')
    if not any(data['found'] for data in report['groups'].values()):
        lines.append('本次范围内没有匹配到公开名称。')
    # Keep discovery separate from semantic evidence. No call is inferred from
    # an example title, its imports, or a name in the diagnostic text.
    unavailable = set(report['errors']) | set(report['otherPlatform'])
    chapters = defaultdict(list)
    for path in by_path:
        if path in unavailable:
            chapters[Path(path).parent.as_posix()].append(path)
    if chapters:
        lines.extend(['## 按章节补查范例', '',
                      '下列课程未计入上面的 API 用法。可在本页搜索章节目录或课名，'
                      '打开源码查看。索引失败的具体诊断见同次生成的 JSON 报告。', ''])
    for chapter, paths in sorted(chapters.items()):
        lines.extend([f'### `{chapter}`', ''])
        for path in paths:
            item = by_path[path]
            if path in report['errors']:
                reason = ('语义索引超出大小限制'
                          if report['errors'][path] == 'semantic index exceeds byte limit'
                          else '未能索引')
            else:
                reason = '适用平台 ' + '、'.join(item.get('platforms') or ['其他平台'])
            notes = [reason]
            if item.get('graphics'):
                notes.append('需要图形环境')
            if item.get('localService'):
                notes.append('需要本地服务 ' + item['localService'])
            lines.append(f"- {lesson_link(path)}（{'，'.join(notes)}）")
        lines.append('')
    return '\n'.join(lines).rstrip() + '\n'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--runtime', type=Path)
    parser.add_argument('--package-root', type=Path, help='Extension root (default: runtime/extlibs)')
    parser.add_argument('--catalog', type=Path, help='IDE commands.json (defaults to runtime/data)')
    parser.add_argument('--chapter', action='extend', nargs='+', default=[], metavar='TRACK/CHAPTER')
    parser.add_argument('--track', choices=TRACKS, action='append')
    parser.add_argument('--report', type=Path, required=True)
    parser.add_argument('--markdown', type=Path, help='Also write a linked API lesson guide')
    args = parser.parse_args()
    if args.markdown and args.markdown.resolve() == args.report.resolve():
        parser.error('--markdown and --report must name different files')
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
    if args.markdown:
        page = markdown_index(report, lessons, args.markdown)
        args.markdown.parent.mkdir(parents=True, exist_ok=True)
        args.markdown.write_text(page, encoding='utf-8')
    print(f"{len(report['checked'])} indexed, {len(report['otherPlatform'])} for other platforms, "
          f"{len(report['errors'])} errors")
    for group, data in report['groups'].items():
        count = len(data['found'])
        print(f"{group}: {count}/{count + len(data['unmatched'])} names referenced")
    return 0 if report['checked'] and not report['errors'] else 1


if __name__ == '__main__':
    raise SystemExit(main())
