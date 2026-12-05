"""Explain failed timing gates from a completed, isolated LSP timing run."""
import argparse
import hashlib
import json
import math
from collections import defaultdict
from pathlib import Path
from statistics import median

from benchmark_lsp_analysis import CALIBRATION_POLICY, evaluate
from check_lsp_release_matrix import host_cpu_idle_by_chain, nonnegative_measurement


THREAD_FIELDS = {'workerThreadId', 'captureThreadId', 'adapterThreadId'}
VARIANTS = ('baseline', 'candidate')


def work_counters(query):
    return {key: value for key, value in query['result']['analysis'].items()
            if key not in THREAD_FIELDS}


def response_facts(query):
    return {key: value for key, value in query['result'].items()
            if key not in ('analysis', 'durationMs')}


def sample(query):
    reported = query['result'].get('durationMs')
    wire = query['ms']
    valid = type(reported) is int and 0 <= reported <= wire
    return dict(pair=query['pair'], generation=query['generation'], wireMs=wire,
                reportedCheckMs=reported, outsideReportedCheckMs=wire - reported if valid else None,
                processCpuMs=query['cpuMs'], processCycles=query['cycles'])


def paired_shifts(pairs):
    fields = ('wireMs', 'processCycles')
    shifts = {field: [] for field in (*fields, 'reportedCheckMs', 'outsideReportedCheckMs')}
    for pair in pairs:
        before, after = (sample(pair[arm]) for arm in VARIANTS)
        for field in fields:
            shifts[field].append(after[field] - before[field])
        if before['outsideReportedCheckMs'] is not None and after['outsideReportedCheckMs'] is not None:
            for field in ('reportedCheckMs', 'outsideReportedCheckMs'):
                shifts[field].append(after[field] - before[field])
    return dict(samples=len(shifts['wireMs']), checkTimeSamples=len(shifts['reportedCheckMs']),
                medianCandidateMinusBaseline={field: median(values) if values else None
                                              for field, values in shifts.items()})


def observed_cpu_step_ms(rows):
    # FILETIME counts in 100 ns units. This is a grid inferred from these
    # samples, independent of any timer resolution configured on the host.
    step = 0
    for row in rows:
        units = row['cpuMs'] * 10_000
        ticks = round(units)
        if not math.isclose(units, ticks, rel_tol=0, abs_tol=1e-6):
            return None
        step = math.gcd(step, ticks)
    return step / 10_000 if step else None


def analyze(plan, result, mode='calibration'):
    repeatability = mode == 'calibration'
    expected_policy = CALIBRATION_POLICY if repeatability else None
    if (mode not in ('calibration', 'comparison') or plan['mode'] != mode or
            not plan['isolatedProcesses'] or plan.get('calibrationPolicy') != expected_policy or
            plan['cpuInteractionChains']):
        raise ValueError(f'Expected an isolated {mode} without separate CPU chains.')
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
    first_arms = {}
    for process in processes:
        first_arms.setdefault((process['case'], process['pair']), process['variant'])
    host_idle = host_cpu_idle_by_chain(plan, processes)
    groups, matched = defaultdict(list), defaultdict(dict)
    invalid_check_times = 0
    for query in queries:
        case, pair, generation, phase, variant = (
            query[name] for name in ('case', 'pair', 'generation', 'phase', 'variant'))
        key = (case, pair, generation, phase)
        if key not in expected or variant not in VARIANTS or variant in matched[key]:
            raise ValueError('Unexpected or duplicate request in the timing run.')
        if (not nonnegative_measurement(query['ms']) or query['ms'] == 0 or
                not nonnegative_measurement(query['cpuMs']) or
                type(query['cycles']) is not int or query['cycles'] < 0):
            raise ValueError('Invalid wire or CPU measurement in the timing run.')
        invalid_check_times += sample(query)['outsideReportedCheckMs'] is None
        matched[key][variant] = query
        groups[case, phase, variant].append(query)
    if len(matched) != len(expected) or any(len(pair) != len(VARIANTS) for pair in matched.values()):
        raise ValueError('The timing run is missing matched requests.')
    if any(response_facts(pair['baseline']) != response_facts(pair['candidate'])
           for pair in matched.values()):
        raise ValueError('Responses differ between matched requests.')

    summary, gates = evaluate(queries, cases, {int(k): v for k, v in plan['declarationRatios'].items()},
                              repeatability=repeatability)
    failed = [g for g in gates if not g['passed']]
    failure_status = 'calibration-failed' if repeatability else 'gates-failed'
    if (result['summary'] != summary or result['gates'] != gates or result['failedGates'] != len(failed) or
            result['status'] != (failure_status if failed else 'passed')):
        raise ValueError('The results and gate summaries disagree.')
    failures, cpu_failures = [], []
    for gate in failed:
        case, phase, metric = gate['name'].split('/')
        if metric == 'cpuP50':
            rows = {arm: groups[case, phase, arm] for arm in VARIANTS}
            data = summary[case][phase]
            cpu_failures.append(dict(
                gate=gate,
                observedCpuStepMs=observed_cpu_step_ms(row for arm_rows in rows.values() for row in arm_rows),
                cpuMedianGapMs=abs(data['baseline']['cpuMs']['p50'] - data['candidate']['cpuMs']['p50']),
                processCyclesP50={arm: data[arm]['cycles']['p50'] for arm in VARIANTS},
                pairedCycleDeltaP50=median(
                    matched[case, row['pair'], row['generation'], phase]['candidate']['cycles'] - row['cycles']
                    for row in rows['baseline']),
                zeroCpuSamples={arm: sum(row['cpuMs'] == 0 for row in arm_rows)
                                for arm, arm_rows in rows.items()}))
            continue
        if metric not in ('wireP50', 'wireP95'):
            continue
        quantile = int(metric[-2:]) / 100
        rows = {}
        for variant in VARIANTS:
            ranked = sorted(groups[case, phase, variant], key=lambda q: q['ms'])
            rows[variant] = sample(ranked[math.ceil(len(ranked) * quantile) - 1])
            rows[variant]['firstArmInPair'] = first_arms[case, rows[variant]['pair']]
            if host_idle:
                rows[variant]['hostIdlePercentDuringProcess'] = host_idle[case, rows[variant]['pair'], variant]
        pairs_for_gate = [matched[case, q['pair'], q['generation'], phase]
                          for q in groups[case, phase, 'baseline']]
        by_order = {arm: paired_shifts(pair for pair in pairs_for_gate
                                      if first_arms[case, pair['baseline']['pair']] == arm)
                    for arm in VARIANTS}
        failures.append(dict(gate=gate, samples=rows, pairedShifts=paired_shifts(pairs_for_gate),
                             pairedShiftsByFirstArm=by_order))
    same_work = sum(work_counters(pair['baseline']) == work_counters(pair['candidate'])
                    for pair in matched.values())
    return dict(requests=len(queries), processes=len(processes), matchedRequests=len(matched),
                matchingWorkCounterPairs=same_work, unavailableCheckTimeSamples=invalid_check_times,
                failedGates=len(failed), failedWireGates=failures, failedCpuGates=cpu_failures)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--result', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--mode', choices=('calibration', 'comparison'), default='calibration')
    args = parser.parse_args()
    try:
        result_path = args.result.resolve(strict=True)
        plan_path = result_path.with_name('plan.json')
        result_raw, plan_raw = result_path.read_bytes(), plan_path.read_bytes()
        result, plan = json.loads(result_raw), json.loads(plan_raw)
        plan_sha = hashlib.sha256(plan_raw).hexdigest()
        if result['planSha256'] != plan_sha:
            raise ValueError('The result does not match the adjacent plan.')
        report = analyze(plan, result, args.mode)
        report['input'] = dict(plan=str(plan_path), planSha256=plan_sha, result=str(result_path),
                               resultSha256=hashlib.sha256(result_raw).hexdigest())
        with args.output.open('x', encoding='utf8', newline='\n') as stream:
            json.dump(report, stream, indent=2)
            stream.write('\n')
    except (OSError, ValueError, TypeError, KeyError) as error:
        parser.exit(2, f'Timing inspection failed: {error}\n')


if __name__ == '__main__':
    main()
