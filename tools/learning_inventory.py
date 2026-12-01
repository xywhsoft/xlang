"""Inventory installed learning inputs and legacy examples without running them."""

import argparse
from collections import defaultdict
import json
from pathlib import Path

from check_learning_examples import PLATFORMS, ROOT, TRACKS, load_catalog


LEGACY = ('tutorial', 'language', 'stdlib', 'extlibs', 'feature_suite')


def examples(directory, runtime):
    return sorted(path.relative_to(runtime).as_posix() for path in directory.rglob('*.xl')
                  if path.is_file())


def inventory(runtime, lessons):
    courses_by_package = defaultdict(list)
    for lesson in lessons:
        extension = lesson.get('extension')
        if extension:
            courses_by_package[extension['name']].append(lesson)

    packages = {}
    for manifest in sorted((runtime / 'extlibs').glob('*/xlang.package.json')):
        data = json.loads(manifest.read_text(encoding='utf-8-sig'))
        name = data['name']
        if name.startswith('_') or data.get('kind') == 'xlang-private-extlib':
            continue
        if name in packages:
            raise ValueError(f'Multiple installed manifests for {name} in {runtime}')
        packages[name] = {
            'version': data['version'],
            'manifest': manifest.relative_to(runtime).as_posix(),
            'declaredCoverage': data.get('coverage', {}).get('mode'),
            'packageExamples': examples(manifest.parent / 'examples', runtime),
            'lessons': [item['path'] for item in courses_by_package[name]
                        if item['extension']['version'] == data['version']],
        }

    unmatched = [item['path'] for name, items in sorted(courses_by_package.items())
                 for item in items if item['path'] not in packages.get(name, {}).get('lessons', ())]
    return {
        'trackCounts': {track: sum(item['path'].startswith(track + '/') for item in lessons)
                        for track in TRACKS},
        'packages': packages,
        'unmatchedPackageLessons': unmatched,
        'legacyExamples': {name: examples(runtime / 'examples' / name, runtime) for name in LEGACY},
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--report', type=Path, required=True)
    args = parser.parse_args()
    lessons = load_catalog()
    reports = {}
    for platform in PLATFORMS:
        runtime = ROOT / 'release' / platform
        if not runtime.is_dir():
            parser.error(f'Missing runtime directory: {runtime}')
        eligible = [lesson for lesson in lessons if platform in lesson.get('platforms', PLATFORMS)]
        report = inventory(runtime, eligible)
        reports[platform] = report
        packages = report['packages']
        covered = sum(bool(row['lessons']) for row in packages.values())
        print(f'{platform}: {len(eligible)} lessons, {covered}/{len(packages)} installed public packages '
              f'with courses, {len(report["unmatchedPackageLessons"])} unmatched lessons')

    args.report.parent.mkdir(parents=True, exist_ok=True)
    args.report.write_text(json.dumps({'schema': 1, 'platforms': reports}, indent=2, ensure_ascii=False)
                           + '\n', encoding='utf-8', newline='\n')


if __name__ == '__main__':
    main()
