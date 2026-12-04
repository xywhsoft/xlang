"""Inventory the installed courses, legacy links, and recorded delivery evidence."""

import argparse
from collections import defaultdict
import json
from pathlib import Path
import re

from check_learning_examples import (
    PLATFORMS, ROOT, SOURCE, TRACKS, digest, extension_inputs, extension_runtime_files, load_catalog,
)


LEGACY = ('tutorial', 'language', 'stdlib', 'extlibs', 'feature_suite', 'http_apps')
CROSSWALKS = {
    'win_x64': {
        'games': 'extlibs/xge/game-mechanics/legacy-topics.md',
        'tutorial': 'language/legacy-topics.md',
        'language': 'language/quick-reference-topics.md',
        'stdlib': 'stdlib/legacy-topics.md',
        'apps': 'stdlib/legacy-apps.md',
        'embedding': 'stdlib/23-embedding/legacy-windows.md',
        'embedded_package': 'stdlib/25-compiled-packages/legacy-windows.md',
        'foundation': 'stdlib/24-runtime-foundations/legacy-windows.md',
        'templates': 'stdlib/26-project-templates/legacy-windows.md',
        'feature_suite': 'language/regression-topics.md',
        'extlibs': 'extlibs/legacy-topics.md',
        'http_apps': 'extlibs/xhttp/README.md',
        'xge': 'extlibs/xge/legacy-topics.md',
        'xge/games': 'extlibs/xge/game-mechanics/legacy-topics.md',
        'xge/tutorial': 'extlibs/xge/drawing/legacy-windows.md',
        'xge/shapes': 'extlibs/xge/shape-compositing/legacy-windows.md',
        'xge3d': 'extlibs/xge3d/legacy-topics.md',
        'xui': 'extlibs/xui/legacy-topics.md',
        'xui/widgets': 'extlibs/xui/control-states/legacy-windows-gallery.md',
        'xui/headless': 'extlibs/xui/document-view/legacy-windows-headless.md',
    },
    'linux_x64': {
        '': 'legacy-linux-root.md',
        'feature_suite': 'language/regression-linux.md',
        'extlibs': 'extlibs/legacy-linux.md',
        'xge': 'extlibs/xge/legacy-topics.md',
        'xge/games': 'extlibs/xge/game-mechanics/legacy-topics.md',
        'xge3d': 'extlibs/xge3d/legacy-topics.md',
        'xui': 'extlibs/xui/legacy-topics.md',
    },
}
PROVENANCE = ROOT / 'dev/release-materials/provenance'


def examples(directory, runtime):
    return sorted(path.relative_to(runtime).as_posix() for path in directory.rglob('*.xl')
                  if path.is_file())


def legacy_examples(runtime):
    directory = runtime / 'examples'
    groups = {name: [] for name in LEGACY}
    if directory.is_dir():
        for group in sorted(directory.iterdir()):
            if group.is_dir() and group.name != 'learn':
                paths = examples(group, runtime)
                if paths or group.name in groups:
                    groups[group.name] = paths
        roots = sorted(path.relative_to(runtime).as_posix() for path in directory.glob('*.xl') if path.is_file())
        if roots:
            groups['rootFiles'] = roots
    return groups


def read_crosswalks(lessons, crosswalks):
    lesson_paths = {item['path'] for item in lessons}
    mapped = {}
    invalid = []
    for group, index in crosswalks.items():
        document = SOURCE / index
        prefix = f'examples/{group}' if group else 'examples'
        for line in document.read_text(encoding='utf-8').splitlines():
            if not line.startswith('| `'):
                continue
            _, old_cell, new_cell, _ = line.split('|', 3)
            originals = re.findall(r'`([^`]+\.xl)`', old_cell)
            if not originals:
                continue
            targets = []
            runnable = set()
            for link in re.findall(r'\]\(([^)]+)\)', new_cell):
                target = (document.parent / link.partition('#')[0]).resolve()
                if target.is_relative_to(SOURCE):
                    relative = target.relative_to(SOURCE).as_posix()
                    if relative in lesson_paths:
                        targets.append(relative)
                        runnable.add(relative)
                        continue
                    if target.name == 'README.md' and target.is_file():
                        chapter_links = re.findall(r'\]\(([^/\\)]+\.xl)\)', target.read_text(encoding='utf-8'))
                        chapter = {Path(relative).with_name(name).as_posix() for name in chapter_links} & lesson_paths
                        if chapter:
                            targets.append(relative)
                            runnable.update(chapter)
                            continue
                invalid.append({'crosswalk': index, 'legacy': originals, 'target': link})
            if not targets and '](' not in new_cell:
                invalid.append({'crosswalk': index, 'legacy': originals, 'target': None})
            for original in originals:
                name = f'{prefix}/{original}'
                if name in mapped:
                    raise ValueError(f'Duplicate legacy link in {index}: {original}')
                mapped[name] = {'crosswalk': index, 'targets': targets, 'catalogLessons': sorted(runnable)}
    return mapped, invalid


def legacy_coverage(groups, mapped, available):
    files = {path for group in groups.values() for path in group}
    present = {}
    for path in sorted(files & mapped.keys()):
        row = mapped[path]
        present[path] = dict(row, eligibleLessons=sorted(available.intersection(row['catalogLessons'])))
    return {
        'mapped': present,
        'unmapped': {group: [path for path in paths if path not in mapped] for group, paths in groups.items()},
        'mappedWithoutEligibleLessons': [path for path, row in present.items() if not row['eligibleLessons']],
        'documentedButAbsent': sorted(mapped.keys() - files),
    }


def package_input_failures(runtime, lessons):
    checks = {}
    failures = {}
    for lesson in lessons:
        extension = lesson.get('extension')
        if extension is None:
            continue
        key = json.dumps(extension, sort_keys=True)
        if key not in checks:
            try:
                packages = extension_inputs(runtime, extension)
                if extension.get('runtimeFiles'):
                    extension_runtime_files(extension, packages)
            except (OSError, ValueError) as error:
                checks[key] = str(error)
            else:
                checks[key] = None
        if checks[key] is not None:
            failures[lesson['path']] = checks[key]
    return failures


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
        'legacyExamples': legacy_examples(runtime),
    }


def delivery_record():
    index = PROVENANCE / 'current-delivery.json'
    if not index.is_file():
        return {'status': 'missingIndex'}, None
    entry = json.loads(index.read_bytes()).get('exampleCurriculum')
    if not entry:
        return {'status': 'missingCurriculumEntry'}, None
    path = (ROOT / entry['provenance']).resolve()
    if path.parent != PROVENANCE or not path.is_file() or digest(path) != entry['sha256']:
        return {'status': 'unverifiedReceipt', 'receipt': entry['provenance']}, None
    return {'status': 'indexed', 'receipt': entry['provenance'], 'sha256': entry['sha256']}, json.loads(path.read_bytes())


def changed_files(directory, expected):
    return sorted(name for name, wanted in expected.items()
                  if not (directory / name).is_file() or digest(directory / name) != wanted)


def recorded_evidence(runtime, platform, receipt, source_changes):
    if receipt is None or platform not in receipt['platforms']:
        return {'status': 'noReceipt'}
    evidence = receipt['platforms'][platform]
    expected = dict(evidence['runtime'])
    expected.update({f'extlibs/{name}/xlang.package.json': sha
                     for name, sha in evidence['extensionManifests'].items()})
    expected.update(evidence.get('packageRuntimeAssetsSha256', {}))
    expected.update(evidence.get('legacyExampleNavigationSha256', {}))
    expected.update({f'examples/learn/{name}': sha for name, sha in receipt['sources'].items()})
    expected['examples/README.md'] = evidence['entrySha256']
    if platform == 'win_x64':
        expected.update(receipt.get('opencvPackagedAotRuntime', {}).get('files', {}))
    elif evidence.get('staticXgeManifestSha256'):
        expected['static/xge3/packages/_xge_native/xlang.package.json'] = evidence['staticXgeManifestSha256']
    runtime_changes = changed_files(runtime, expected)
    return {
        'status': 'changedInputs' if source_changes or runtime_changes else 'matchingInputs',
        'recordedLessonCounts': {mode: evidence[mode] for mode in ('checkAndJit', 'aot', 'independentCHosts')},
        'changedRuntimeFiles': runtime_changes,
    }


def recorded_legacy_failures(runtime, platform, receipt, files):
    if receipt is None or platform != 'win_x64':
        return {}
    failed = {}
    runtime_changed = changed_files(runtime, receipt['platforms'][platform]['runtime'])
    for name, evidence in receipt.get('legacyHttpAppsCrosswalk', {}).get('legacyScripts', {}).items():
        path = f'examples/http_apps/{name}'
        if evidence.get('checkExitCode') and path in files:
            failed[path] = {
                'recordedCheckExitCode': evidence['checkExitCode'],
                'inputsMatch': not runtime_changed and digest(runtime / path) == evidence['sha256'],
            }
    return failed


def coverage_totals(report):
    availability = report['courseAvailability']
    legacy = report['legacyCrosswalk']
    by_group = {group: len(paths) for group, paths in report['legacyExamples'].items()}
    return {
        'trackCounts': report['trackCounts'],
        'legacyScripts': sum(by_group.values()),
        'legacyScriptsWithCourseLinks': len(legacy['mapped']),
        'legacyScriptsByGroup': by_group,
        'legacyScriptsWithoutLinksByGroup': {group: len(paths) for group, paths in legacy['unmapped'].items()},
        'lessonsRequiringLocalServices': len(availability['localServices']),
        'lessonsRequiringGraphics': len(availability['graphics']),
        'lessonsForOtherPlatforms': len(availability['otherPlatforms']),
        'recordedLegacyCheckFailures': len(report['recordedLegacyCheckFailures']),
        'lessonsRequiringAheadOfTime': len(availability['aotOnly']),
        'legacyScriptsWithOnlyUnavailableCourseLinks': legacy['mappedWithoutEligibleLessons'],
        'lessonsWithPackageInputFailures': len(availability['packageInputFailures']),
    }


def recorded_coverage_differences(report, platform, receipt):
    receipt = receipt or {}
    recorded = receipt.get('coverageAudit', {}).get(platform, {})
    differences = {key: {'recorded': recorded[key], 'observed': value}
                   for key, value in coverage_totals(report).items() if key in recorded and recorded[key] != value}
    skipped = receipt.get('platforms', {}).get(platform, {}).get('platformLessonsSkipped')
    if skipped is not None:
        observed = set(report['courseAvailability']['otherPlatforms'])
        missing = sorted(observed - set(skipped))
        extra = sorted(set(skipped) - observed)
        if missing or extra:
            differences['platformLessonsSkipped'] = {'missingInReceipt': missing, 'extraInReceipt': extra}
    return differences


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--report', type=Path, required=True)
    args = parser.parse_args()
    lessons = load_catalog()
    invalid_targets = []
    delivery, receipt = delivery_record()
    source_changes = []
    if receipt is not None:
        expected = receipt['sources']
        source_files = {path.relative_to(SOURCE).as_posix() for path in SOURCE.rglob('*') if path.is_file()}
        source_changes = sorted(set(changed_files(SOURCE, expected)) | (source_files - expected.keys()))
        delivery['changedCurriculumSources'] = source_changes
    reports = {}
    for platform in PLATFORMS:
        runtime = ROOT / 'release' / platform
        if not runtime.is_dir():
            parser.error(f'Missing runtime directory: {runtime}')
        mappings, invalid = read_crosswalks(lessons, CROSSWALKS[platform])
        invalid_targets.extend(dict(item, platform=platform) for item in invalid)
        eligible = [lesson for lesson in lessons if platform in lesson.get('platforms', PLATFORMS)]
        report = inventory(runtime, eligible)
        selected = {item['path'] for item in eligible}
        package_failures = package_input_failures(runtime, eligible)
        report['courseAvailability'] = {
            'otherPlatforms': sorted({item['path'] for item in lessons} - selected),
            'localServices': {item['path']: item['localService'] for item in eligible if 'localService' in item},
            'graphics': {item['path']: item['graphics'] for item in eligible if 'graphics' in item},
            'aotOnly': sorted(item['path'] for item in eligible if item.get('examplePackage', {}).get('aotOnly')),
            'packageInputFailures': package_failures,
        }
        report['legacyCrosswalk'] = legacy_coverage(report['legacyExamples'], mappings, selected - package_failures.keys())
        legacy_files = {path for paths in report['legacyExamples'].values() for path in paths}
        report['recordedLegacyCheckFailures'] = recorded_legacy_failures(runtime, platform, receipt, legacy_files)
        report['qualificationEvidence'] = recorded_evidence(runtime, platform, receipt, source_changes)
        report['qualificationEvidence']['coverageDifferences'] = recorded_coverage_differences(report, platform, receipt)
        reports[platform] = report
        packages = report['packages']
        covered = sum(bool(row['lessons']) for row in packages.values())
        print(f'{platform}: {len(eligible)} lessons, {covered}/{len(packages)} installed public packages '
              f'with courses, {len(report["unmatchedPackageLessons"])} unmatched lessons')
        linked = len(report['legacyCrosswalk']['mapped'])
        status = report['qualificationEvidence']['status']
        print(f'  {linked}/{len(legacy_files)} legacy scripts linked; delivery evidence: {status}')
        if report['qualificationEvidence']['coverageDifferences']:
            fields = ', '.join(report['qualificationEvidence']['coverageDifferences'])
            print(f'  Receipt coverage differs in: {fields}')

    args.report.parent.mkdir(parents=True, exist_ok=True)
    result = {'schema': 1, 'delivery': delivery, 'invalidCrosswalkTargets': invalid_targets, 'platforms': reports}
    args.report.write_text(json.dumps(result, indent=2, ensure_ascii=False) + '\n', encoding='utf-8', newline='\n')


if __name__ == '__main__':
    main()
