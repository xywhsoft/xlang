"""Verify Windows IDE/LSP release evidence against the candidate and installed baseline."""
from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path, PureWindowsPath
import sys

from check_lsp_release_matrix import (
    ANALYSIS_BASELINE_FILES, BASELINE_FILES, CANDIDATE_FILES, ROOT, audit_matrix, read_json, require, sha,
    verify_candidate, verify_files,
)
from check_lsp_paired_protocol import check_protocol_runs
from lsp_functional_resume import image, verify_resume


def read_record(path, expected=None):
    data = path.read_bytes()
    digest = hashlib.sha256(data).hexdigest()
    require(expected is None or digest == expected, f'Evidence digest differs: {path}')
    record = json.loads(data)
    require(isinstance(record, dict), f'Evidence is not a JSON object: {path}')
    return record, digest


def reported_record(entry):
    path = (ROOT / entry['path']).resolve(strict=True)
    record, digest = read_record(path, entry['sha256'])
    return record, dict(path=str(path), sha256=digest)


def check_runs(rows, name_key, expected):
    names = {row[name_key] for row in rows}
    require(len(names) == len(rows) and all(isinstance(name, str) for name in names) and
            all(type(row['exit']) is int and row['exit'] == 0 for row in rows),
            'Missing, duplicate or failed acceptance runs.')
    count = sum(not name.endswith('-build') for name in names)
    require(expected > 0 and count == expected, 'Acceptance run count differs from the candidate report.')
    return count


def check_workspace_coverage(workspace, expected):
    def store_stats(stores):
        return isinstance(stores, dict) and all(isinstance(stores.get(name), dict)
                                                for name in ('moduleStore', 'entityStore'))

    cycles = workspace['closeCycles']
    repeated = workspace['repeatedClose']
    require(type(cycles) is int and cycles == expected['closeCycles'] and cycles > 0 and
            isinstance(repeated, list) and len(repeated) == cycles - 1 and
            store_stats(workspace['closedStores']) and
            all(row['cycle'] == cycle and store_stats(row['stores'])
                for cycle, row in enumerate(repeated, start=2)),
            'Workspace acceptance has incomplete close cycles.')
    edits = workspace['memberEdits']
    require(isinstance(edits, list) and len(edits) == expected['edits'] and
            len({(row['member'], row['phase']) for row in edits}) == len(edits) and
            all(row['work']['captured'] == 1 and row['work']['reused'] == workspace['roots'] - 1 for row in edits),
            'Workspace acceptance has incomplete member edits.')


def check_correctness(report, candidate_directory):
    candidate = report['candidate']
    baseline = report['liveReleaseAfter']
    installed_pair = {**baseline, **{name: candidate[name] for name in baseline.keys() & candidate.keys()}}
    gui, gui_ref = reported_record(report['gui'])
    require(gui['status'] == 'passed' and gui['candidate'] == candidate and
            gui['isolatedRuntimeBefore'] == installed_pair and
            gui['liveReleaseBefore'] == gui['liveReleaseAfter'] == baseline,
            'IDE acceptance belongs to a different runtime or failed.')
    gui_count = check_runs(gui['runs'], 'label', report['guiChecks'])

    build = read_json(candidate_directory / 'gui-candidate-build-inputs.json')
    selection_required = any(PureWindowsPath(path).name == 'language_selection.inc'
                             for path in build.get('inputs', ()))
    protocol, protocol_ref = reported_record(report['protocol'])
    require(protocol['status'] == 'passed' and protocol['serverSha256'] == candidate['xlang-ls.exe'] and
            protocol['passed'] == len(protocol['suites']), 'Protocol acceptance belongs to a different server or failed.')
    protocol_count = check_runs(protocol['suites'], 'name', report['protocolGroups'])
    type_hierarchy_required = report.get('typeHierarchyGuiRequired', False)
    if selection_required or type_hierarchy_required or 'inputReportSha256' in protocol:
        check_protocol_runs(protocol, Path(protocol_ref['path']), report['matrixInput']['sha256'], baseline,
                            candidate['xlang_ide_xge.dll'], selection_required=selection_required,
                            type_hierarchy_required=type_hierarchy_required, candidate_version=report['candidateVersion'])
    require(gui_count >= 11 and protocol_count >= 46, 'Incomplete paired IDE or protocol coverage.')

    if selection_required:
        require(gui.get('inputReportSha256') == report['matrixInput']['sha256'] and
                any(row['label'] == 'selection_view_test-build' for row in gui['runs']),
                'The candidate requires the native selection fixture for its paired GUI.')
        for name, mode in (('selection_view_test', b'automatic sync'),
                           ('selection_view_test-manual', b'on-demand sync')):
            run = next((row for row in gui['runs'] if row['label'] == name), None)
            log = Path(gui_ref['path']).parent / (name + '.log')
            require(run is not None and sha(log) == run['logSha256'],
                    f'{name} did not reach native acceptance.')
            output = log.read_bytes()
            require(b'selection_view_test passed:' in output and mode in output,
                    f'{name} did not reach native acceptance.')

    if '-DXIDE_ENABLE_XUI_INLAYS=1' in build.get('flags', ()):
        inlay_run = next((row for row in gui['runs'] if row['label'] == 'inlay_view_test'), None)
        require(inlay_run is not None and
                any(row['label'] == 'inlay_view_test-build' for row in gui['runs']) and
                any(row['name'] == 'inlay_hints' for row in protocol['suites']),
                'The inlay-enabled candidate requires native IDE and LSP inlay tests.')
        require(gui.get('inputReportSha256') == report['matrixInput']['sha256'],
                'The inlay GUI run belongs to a different input report.')
        log = Path(gui_ref['path']).parent / 'inlay_view_test.log'
        require(sha(log) == inlay_run.get('logSha256') and b'inlay_view_test passed:' in log.read_bytes(),
                'The inlay GUI run did not reach native acceptance.')

    if report.get('signatureHelpGuiRequired'):
        require(gui.get('inputReportSha256') == report['matrixInput']['sha256'] and
                any(row['name'] == 'signature_help' for row in protocol['suites']),
                'The signature acceptance belongs to a different input or lacks its protocol checks.')
        gui_dir = Path(gui_ref['path']).parent
        for name in ('signature_view_test', 'signature_frame_test'):
            run = next((row for row in gui['runs'] if row['label'] == name), None)
            require(run is not None and any(row['label'] == name + '-build' for row in gui['runs']),
                    f'The candidate requires the native {name} fixture.')
            log = gui_dir / (name + '.log')
            require(sha(log) == run['logSha256'] and (name + ' passed:').encode() in log.read_bytes(),
                    f'{name} did not reach native acceptance.')
        require(sha(gui_dir / 'signature-frame.xl') == gui.get('signatureFrameSourceSha256'),
                'The signature frame input changed after validation.')

    if type_hierarchy_required:
        require(gui.get('inputReportSha256') == report['matrixInput']['sha256'] and
                any(row['label'] == 'call_hierarchy_view_test-build' for row in gui['runs']),
                'The candidate requires the native hierarchy fixture for its paired GUI.')
        for name, mode in (('call_hierarchy_view_test-types', b'automatic language service'),
                           ('call_hierarchy_view_test-types-manual', b'on-demand language service')):
            run = next((row for row in gui['runs'] if row['label'] == name), None)
            log = Path(gui_ref['path']).parent / (name + '.log')
            require(run is not None and sha(log) == run['logSha256'],
                    f'{name} did not reach native acceptance.')
            output = log.read_bytes()
            require(b'call_hierarchy_view_test passed:' in output and b'type hierarchy,' in output and mode in output,
                    f'{name} did not reach native acceptance.')

    workspace_entry = report['largeWorkspace']
    workspace, workspace_ref = reported_record(workspace_entry['result'])
    require(workspace['status'] == 'passed' and type(workspace['exit']) is int and workspace['exit'] == 0 and
            workspace['serverVersion'] == report['candidateVersion'] and
            workspace['serverSha256'] == candidate['xlang-ls.exe'] and
            workspace['sourceLines'] == workspace_entry['sourceLines'] > 0 and
            workspace['roots'] == workspace_entry['roots'] > 0,
            'Workspace acceptance belongs to a different server or was incomplete.')
    check_workspace_coverage(workspace, workspace_entry)
    return dict(gui=dict(**gui_ref, checks=gui_count), protocol=dict(**protocol_ref, groups=protocol_count),
                workspace=dict(**workspace_ref, lines=workspace['sourceLines']))


def check_matrix(path, mode, report, report_digest, expected_digest=None):
    if path is None:
        return dict(status='missing')
    receipt, digest = read_record(path, expected_digest)
    baseline, candidate = report['liveReleaseAfter'], report['candidate']
    recorded_baseline, recorded_candidate = baseline, candidate
    reused_input = None
    if (mode in ('calibration', 'comparison') and 'matrixInput' in report and
            receipt['candidateReportSha256'] != report_digest):
        matrix_input, binding = reported_record(report['matrixInput'])
        identity = ('platform', 'installedVersion', 'candidateVersion', 'candidate')
        require(all(matrix_input[field] == report[field] for field in identity),
                'The original matrix input identifies a different candidate.')
        recorded_baseline = matrix_input['liveReleaseAfter']
        require(all(recorded_baseline[name] == baseline[name] for name in ANALYSIS_BASELINE_FILES),
                'The original matrix input identifies a different analysis baseline.')
        report_digest = binding['sha256']
    if receipt['candidateReportSha256'] != report_digest and 'candidateReport' in receipt:
        # These matrices exercise stdio only. The paired IDE and decoder still
        # need fresh receipts for the current GUI and its private SDK.
        completed = {
            'functional-only': ('functional-results-passed',),
            'calibration': ('calibration-passed', 'calibration-failed'),
            'comparison': ('performance-matrix-passed', 'gates-failed'),
        }
        label = 'Functional' if mode == 'functional-only' else mode.capitalize()
        require(receipt['status'] in completed[mode], f'{label} matrix must be complete before reuse.')
        original, reused_input = reported_record(dict(path=receipt['candidateReport'],
                                                     sha256=receipt['candidateReportSha256']))
        require(all(original[field] == report[field] for field in ('platform', 'installedVersion', 'candidateVersion')),
                f'{label} matrix input identifies a different platform or server version.')
        recorded_baseline, recorded_candidate = original['liveReleaseAfter'], original['candidate']
        for name in ANALYSIS_BASELINE_FILES:
            require(recorded_baseline[name] == baseline[name], f'{label} matrix baseline changed: {name}')
        require(recorded_candidate['xlang-ls.exe'] == candidate['xlang-ls.exe'],
                f'{label} matrix candidate language server changed.')
        report_digest = reused_input['sha256']
    require(receipt['schema'] == 1 and receipt['inputsVerified'] is True and receipt['mode'] == mode and
            receipt['candidateReportSha256'] == report_digest and receipt['installedHashes'] == recorded_baseline and
            receipt['candidateHashes'] == recorded_candidate and receipt['baselineVersion'] == report['installedVersion'] and
            receipt['candidateVersion'] == report['candidateVersion'], f'{mode} matrix identifies a different candidate.')
    reference = dict(path=str(path), sha256=digest)
    if receipt['status'] in ('resource-preflight', 'benchmark-failed'):
        require(receipt['performanceMatrixPassed'] is False, f'Inconsistent {mode} failure receipt.')
        return dict(**reference, status=receipt['status'], error=receipt['error'])

    plan, plan_digest = read_record(path.parent / 'benchmark/plan.json', receipt['planSha256'])
    result, _ = read_record(path.parent / 'benchmark/result.json', receipt['resultSha256'])
    require(result['planSha256'] == plan_digest and result['status'] == receipt['benchmarkStatus'],
            f'{mode} result disagrees with its plan or receipt.')
    command = receipt['command']
    verify_resume(plan, result, command, receipt)
    wait_option = '--pair-headroom-wait-seconds'
    wait = plan.get('pairHeadroomWaitSeconds', 0)
    require(command.count(wait_option) == bool(wait) and
            (not wait or command[command.index(wait_option) + 1] == str(wait)),
            f'{mode} command disagrees with its pair headroom policy.')
    for role in ('server', 'client'):
        option = f'--{role}-cpu-mask'
        mask = plan.get('cpuAffinity', {}).get(role + 'Mask')
        require(command.count(option) == (mask is not None) and
                (mask is None or int(command[command.index(option) + 1], 0) == mask),
                f'{mode} command disagrees with its CPU affinity policy.')
    base_image = PureWindowsPath(command[command.index('--baseline') + 1])
    other_image = PureWindowsPath(command[command.index('--candidate') + 1])
    require(base_image.name == 'xlang-ls.exe' and base_image.parent == other_image.parent and
            (base_image == other_image) == (mode == 'calibration'), f'{mode} selected the wrong benchmark images.')
    images = {base_image: baseline['xlang-ls.exe']}
    if mode != 'calibration':
        images[other_image] = candidate['xlang-ls.exe']
    for name in ('xl.dll', 'xlc.dll', 'xge.dll'):
        require(plan['protected'].get(str(base_image.with_name(name))) == baseline[name],
                f'{mode} used different runtime bytes: {name}')
    pairs = plan['pairs']
    require(type(pairs) is int and 2 <= pairs <= 32, f'Invalid pair count for {mode}.')
    extra = plan.get('smallPairs')
    require(receipt.get('smallPairs') == extra and command.count('--small-pairs') == (extra is not None) and
            (extra is None or (image(command, '--small-pairs') == str(extra) and
                               command.count('--pairs') == 1 and image(command, '--pairs') == str(pairs))),
            f'{mode} command disagrees with its process pair counts.')
    audited = audit_matrix(plan, result, mode, pairs, receipt['benchmarkExit'], images)
    require(all(receipt[key] == value for key, value in audited.items()), f'{mode} summary differs from the raw evidence.')
    if reused_input is not None:
        reference['originalMatrixInput'] = reused_input
    return dict(**reference, **audited, pairs=pairs)


def check_functional(report):
    functional = report['functionalMatrix']
    receipt = functional['result']
    verified = check_matrix((ROOT / receipt['path']).resolve(strict=True), 'functional-only', report,
                            report['matrixInput']['sha256'], receipt['sha256'])
    require(verified['status'] == 'functional-results-passed', 'Functional matrix did not pass.')
    require(all(functional[key] == verified[key] for key in ('queries', 'processes')),
            'Functional matrix counts differ from the candidate report.')
    return verified


def check_sampling(calibration, comparison):
    if 'smallPairs' in calibration or 'smallPairs' in comparison:
        require(all(calibration.get(key) == comparison.get(key) for key in ('pairs', 'smallPairs')),
                'Calibration and comparison must use the same expanded sampling plan.')
    require(calibration.get('pairHeadroomWaitSeconds', 0) == comparison.get('pairHeadroomWaitSeconds', 0),
            'Calibration and comparison must use the same pair headroom policy.')
    require(calibration.get('cpuAffinity') == comparison.get('cpuAffinity'),
            'Calibration and comparison must use the same CPU affinity policy.')


def run(args):
    runtime = (ROOT / 'release/win_x64').resolve(strict=True)
    path = args.candidate_report.resolve(strict=True)
    report, digest, candidate = verify_candidate(path, runtime, args.candidate_dir)
    checks = check_correctness(report, candidate)
    checks['functionalMatrix'] = check_functional(report)
    for mode in ('calibration', 'comparison'):
        receipt = getattr(args, mode)
        checks[mode] = check_matrix(receipt.resolve(strict=True) if receipt else None, mode, report, digest)
    verify_files(runtime, report['liveReleaseAfter'], BASELINE_FILES)
    verify_files(candidate, report['candidate'], CANDIDATE_FILES)
    require(sha(path) == digest, 'Candidate report changed during evidence verification.')
    ready = (checks['calibration']['status'] == 'calibration-passed' and
             checks['comparison']['status'] == 'performance-matrix-passed')
    if ready:
        check_sampling(checks['calibration'], checks['comparison'])
    return dict(schema=1, status='ready' if ready else 'performance-pending', platform=report['platform'],
                candidateReport=str(path), candidateReportSha256=digest, candidateDirectory=str(candidate),
                candidateVersion=report['candidateVersion'], installedVersion=report['installedVersion'],
                candidateHashes=report['candidate'], installedHashes=report['liveReleaseAfter'], checks=checks)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--candidate-report', type=Path, required=True)
    parser.add_argument('--candidate-dir', type=Path, help='Restored location of the same candidate files.')
    parser.add_argument('--calibration', type=Path, help='Same-version matrix qualification.json.')
    parser.add_argument('--comparison', type=Path, help='Baseline versus candidate matrix qualification.json.')
    parser.add_argument('--output', type=Path, required=True, help='New readiness JSON outside release/.')
    args = parser.parse_args()
    try:
        output = args.output.resolve()
        require(not output.is_relative_to((ROOT / 'release').resolve()), 'Place readiness evidence outside release/.')
        result = run(args)
        with output.open('x', encoding='utf8', newline='\n') as stream:
            json.dump(result, stream, indent=2)
            stream.write('\n')
    except (OSError, ValueError, KeyError, TypeError, IndexError) as error:
        print(f'Invalid release evidence: {error}', file=sys.stderr)
        return 3
    print(json.dumps(dict(status=result['status'], checks={key: row.get('status', 'passed')
                     for key, row in result['checks'].items()})))
    return 0 if result['status'] == 'ready' else 2


if __name__ == '__main__':
    sys.exit(main())
