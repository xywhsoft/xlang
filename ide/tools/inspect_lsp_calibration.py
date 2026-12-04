"""Explain failed wire-time gates from a completed, isolated LSP calibration."""
import argparse
import hashlib
import json
import math
from collections import defaultdict
from pathlib import Path

from benchmark_lsp_analysis import CALIBRATION_POLICY, evaluate
from check_lsp_release_matrix import host_cpu_idle_by_chain, nonnegative_measurement


THREAD_FIELDS = {'workerThreadId', 'captureThreadId', 'adapterThreadId'}
VARIANTS = ('baseline', 'candidate')


def work_counters(query):
    return {key: value for key, value in query['result']['analysis'].items()
            if key not in THREAD_FIELDS}


def sample(query):
    reported = query['result'].get('durationMs')
    wire = query['ms']
    valid = type(reported) is int and 0 <= reported <= wire
    return dict(pair=query['pair'], generation=query['generation'], wireMs=wire,
                reportedCheckMs=reported, outsideReportedCheckMs=wire - reported if valid else None,
                processCpuMs=query['cpuMs'], processCycles=query['cycles'])


def analyze(plan, result):
    if (plan['mode'] != 'calibration' or not plan['isolatedProcesses'] or
            plan.get('calibrationPolicy') != CALIBRATION_POLICY or plan['cpuInteractionChains']):
        raise ValueError('Expected an isolated symmetric calibration without separate CPU chains.')
    cases, queries = plan['cases'], result['queries']
    pairs = plan['pairs']
    if not cases or type(pairs) is not int or pairs < 2:
        raise ValueError('Expected multiple process pairs and at least one scenario.')
    expected = set()
    for case in cases:
        generations = plan['caseGenerations'][case]
        phases = ['cold', 'first', *(['hot'] * (len(generations) - 3)), 'exact']
        for generation, phase in zip(generations, phases, strict=True):
            expected.update((case, pair, generation, phase) for pair in range(pairs))
    processes = result['processes']
    expected_processes = {(case, pair, variant) for case in cases for pair in range(pairs) for variant in VARIANTS}
    if (len(processes) != len(expected_processes) or
            {(p['case'], p['pair'], p['variant']) for p in processes} != expected_processes or
            any(type(p['exit']) is not int or p['exit'] != 0 or p['cleanupErrors'] for p in processes)):
        raise ValueError('The process chains are incomplete.')
    host_idle = host_cpu_idle_by_chain(plan, processes)
    groups, matched = defaultdict(list), defaultdict(dict)
    invalid_check_times = 0
    for query in queries:
        case, pair, generation, phase, variant = (
            query[name] for name in ('case', 'pair', 'generation', 'phase', 'variant'))
        key = (case, pair, generation, phase)
        if key not in expected or variant not in VARIANTS or variant in matched[key]:
            raise ValueError('Unexpected or duplicate request in the calibration.')
        if (not nonnegative_measurement(query['ms']) or query['ms'] == 0 or
                not nonnegative_measurement(query['cpuMs']) or
                type(query['cycles']) is not int or query['cycles'] < 0):
            raise ValueError('Invalid wire or CPU measurement in the calibration.')
        invalid_check_times += sample(query)['outsideReportedCheckMs'] is None
        matched[key][variant] = query
        groups[case, phase, variant].append(query)
    if len(matched) != len(expected) or any(len(pair) != len(VARIANTS) for pair in matched.values()):
        raise ValueError('The calibration is missing matched requests.')

    summary, gates = evaluate(queries, cases, {int(k): v for k, v in plan['declarationRatios'].items()},
                              repeatability=True)
    failed = [g for g in gates if not g['passed']]
    if (result['summary'] != summary or result['gates'] != gates or result['failedGates'] != len(failed) or
            result['status'] != ('calibration-failed' if failed else 'passed')):
        raise ValueError('The results and gate summaries disagree.')
    failures = []
    for gate in failed:
        names = gate['name'].split('/')
        if names[-1] not in ('wireP50', 'wireP95'):
            continue
        case, phase, metric = names
        quantile = int(metric[-2:]) / 100
        rows = {}
        for variant in VARIANTS:
            ranked = sorted(groups[case, phase, variant], key=lambda q: q['ms'])
            rows[variant] = sample(ranked[math.ceil(len(ranked) * quantile) - 1])
            if host_idle:
                rows[variant]['hostIdlePercentDuringProcess'] = host_idle[case, rows[variant]['pair'], variant]
        failures.append(dict(gate=gate, samples=rows))
    same_work = sum(work_counters(pair['baseline']) == work_counters(pair['candidate'])
                    for pair in matched.values())
    return dict(requests=len(queries), processes=len(processes), matchedRequests=len(matched),
                matchingWorkCounterPairs=same_work, unavailableCheckTimeSamples=invalid_check_times,
                failedGates=len(failed), failedWireGates=failures)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--result', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    try:
        result_path = args.result.resolve(strict=True)
        plan_path = result_path.with_name('plan.json')
        result_raw, plan_raw = result_path.read_bytes(), plan_path.read_bytes()
        result, plan = json.loads(result_raw), json.loads(plan_raw)
        plan_sha = hashlib.sha256(plan_raw).hexdigest()
        if result['planSha256'] != plan_sha:
            raise ValueError('The result does not match the adjacent plan.')
        report = analyze(plan, result)
        report['input'] = dict(plan=str(plan_path), planSha256=plan_sha, result=str(result_path),
                               resultSha256=hashlib.sha256(result_raw).hexdigest())
        with args.output.open('x', encoding='utf8', newline='\n') as stream:
            json.dump(report, stream, indent=2)
            stream.write('\n')
    except (OSError, ValueError, TypeError, KeyError) as error:
        parser.exit(2, f'Calibration inspection failed: {error}\n')


if __name__ == '__main__':
    main()
