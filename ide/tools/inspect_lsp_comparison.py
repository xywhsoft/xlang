"""Check how an audited LSP comparison depends on individual process pairs."""

import argparse
import json
from pathlib import Path
import sys

from benchmark_lsp_analysis import evaluate, sha
from check_lsp_release_candidate import check_matrix, read_record
from check_lsp_release_matrix import ROOT, require, verify_candidate
from lsp_functional_resume import pair_counts


def inspect(plan, result):
    counts = pair_counts(plan)
    ratios = {int(size): ratio for size, ratio in plan['declarationRatios'].items()}
    original_passes = {gate['name'] for gate in result['gates'] if gate['passed']}
    rows_by_case = {case: [] for case in plan['cases']}
    for row in result['queries']:
        rows_by_case[row['case']].append(row)

    cases = {}
    for case, spec in plan['cases'].items():
        failed_by_pair = []
        sensitive = {}
        for omitted in range(counts[case]):
            retained = [row for row in rows_by_case[case] if row['pair'] != omitted]
            _, gates = evaluate(retained, {case: spec}, ratios)
            new_failures = 0
            for gate in gates:
                if gate['passed'] or gate['name'] not in original_passes:
                    continue
                new_failures += 1
                sensitive.setdefault(gate['name'], []).append(dict(
                    omittedPair=omitted, actual=gate['actual'], limit=gate['limit']))
            failed_by_pair.append(new_failures)
        if sensitive:
            cases[case] = dict(newFailuresByOmittedPair=failed_by_pair, gates=sensitive)

    return dict(fullSampleGatesPassed=len(original_passes), trials=sum(counts.values()),
                sensitiveCases=len(cases), sensitiveGates=sum(len(case['gates']) for case in cases.values()),
                sensitiveTrials=sum(sum(n > 0 for n in case['newFailuresByOmittedPair'])
                                    for case in cases.values()), cases=cases)


def run(args):
    runtime = (ROOT / 'release/win_x64').resolve(strict=True)
    report_path = args.candidate_report.resolve(strict=True)
    report, report_sha, _ = verify_candidate(report_path, runtime, args.candidate_dir)
    comparison = args.comparison.resolve(strict=True)
    receipt, receipt_sha = read_record(comparison)
    verified = check_matrix(comparison, 'comparison', report, report_sha, receipt_sha)
    require(verified['status'] in ('performance-matrix-passed', 'gates-failed'),
            'A complete comparison is required.')
    plan, plan_sha = read_record(comparison.parent / 'benchmark/plan.json', receipt['planSha256'])
    result, result_sha = read_record(comparison.parent / 'benchmark/result.json', receipt['resultSha256'])
    findings = inspect(plan, result)
    require(sha(comparison) == receipt_sha and sha(report_path) == report_sha,
            'The comparison or candidate report changed during inspection.')
    return dict(scope='Leave one complete process pair out per scenario, retaining the original labels.',
                candidateReport=dict(path=str(report_path), sha256=report_sha),
                comparison=dict(path=str(comparison), sha256=receipt_sha, status=verified['status']),
                planSha256=plan_sha, resultSha256=result_sha, **findings)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--candidate-report', type=Path, required=True)
    parser.add_argument('--candidate-dir', type=Path)
    parser.add_argument('--comparison', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    try:
        output = args.output.resolve()
        require(not output.is_relative_to((ROOT / 'release').resolve()), 'Write diagnostics outside release/.')
        result = run(args)
        with output.open('x', encoding='utf8', newline='\n') as stream:
            json.dump(result, stream, indent=2)
            stream.write('\n')
    except (OSError, ValueError, TypeError, IndexError, KeyError) as error:
        parser.exit(2, f'Comparison inspection failed: {error}\n')
    print(json.dumps({key: result[key] for key in ('trials', 'sensitiveCases', 'sensitiveGates', 'sensitiveTrials')}))
    return 0


if __name__ == '__main__':
    sys.exit(main())
