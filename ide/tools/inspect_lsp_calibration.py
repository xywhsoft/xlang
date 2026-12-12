"""Explain failed timing gates from a completed, isolated LSP timing run."""
import argparse
import hashlib
import json
import math
from collections import Counter, defaultdict
from itertools import chain
from pathlib import Path
from statistics import median

from benchmark_lsp_analysis import CALIBRATION_POLICY, distribution, evaluate, work_counters
from check_lsp_release_matrix import host_cpu_idle_by_chain, nonnegative_measurement
from lsp_functional_resume import pair_counts


VARIANTS = ('baseline', 'candidate')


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


def hot_cpu_samples(rows):
    """Describe the ordinary hot requests, without adding time between them.

    The release gate uses the lower nearest-rank median. On a coarse clock,
    a few readings crossing its rank can move that median by a whole tick.
    The sum of the sampled intervals is distinct from a continuous window.
    """
    samples = len(rows)
    cpu = [row['cpuMs'] for row in rows]
    p50 = distribution(cpu)['p50']
    rank = (samples + 1) // 2
    below = sum(value < p50 for value in cpu)
    through = below + cpu.count(p50)
    total = math.fsum(cpu)
    return dict(samples=samples, zeroCpuSamples=cpu.count(0), cpuP50Ms=p50,
                medianRank=rank, equalRanks=[below + 1, through],
                sampledCpuTotalMs=total, sampledCpuMeanMs=total / samples,
                processCyclesP50=distribution(row['cycles'] for row in rows)['p50'],
                processCyclesTotal=sum(row['cycles'] for row in rows))


def wire_tail(rows, limit, rank):
    """Show the concentration of all observations above the original limit."""
    per_pair = Counter(row['pair'] for row in rows if row['ms'] > limit)
    return dict(samples=len(rows), allowedAboveLimit=len(rows) - rank,
                aboveLimit=sum(per_pair.values()), aboveLimitByPair=dict(sorted(per_pair.items())))


def cpu_chain_evidence(processes, queries, extensions):
    """Verify continuous CPU windows against the requests they span."""
    counts = defaultdict(int)
    sampled_cpu = defaultdict(float)
    sampled_cycles = defaultdict(int)
    for rows, window in ((queries, 'cadence'), (extensions, 'extension')):
        for row in rows:
            if row['phase'] in ('cold', 'exact'):
                continue
            key = row['case'], row['pair'], row['variant'], window
            counts[key] += 1
            sampled_cpu[key] += row['cpuMs']
            sampled_cycles[key] += row['cycles']

    windows = defaultdict(list)
    for process in processes:
        case, pair, arm = (process[key] for key in ('case', 'pair', 'variant'))
        cadence_key = case, pair, arm, 'cadence'
        extension_key = case, pair, arm, 'extension'
        whole = process['cpuChain']
        extension = process.get('cpuExtensionChain')
        cadence = process.get('cpuCadenceChain')
        extra_count = counts[extension_key]
        if bool(extra_count) != (extension is not None) or bool(extra_count) != (cadence is not None):
            raise ValueError('Missing or unplanned CPU extension window.')
        if extra_count:
            parts = ((cadence_key, cadence), (extension_key, extension))
        else:
            parts = ((cadence_key, whole),)
        for key, window in parts:
            if (not isinstance(window, dict) or type(window['queries']) is not int or
                    window['queries'] != counts[key] or window['queries'] == 0 or
                    not nonnegative_measurement(window['cpuMs']) or
                    window['cpuMs'] + 1e-6 < sampled_cpu[key] or
                    type(window['cycles']) is not int or window['cycles'] < sampled_cycles[key]):
                raise ValueError('CPU window disagrees with its sampled requests.')
            windows[case, arm, key[-1]].append(window)
        if extra_count and (not isinstance(whole, dict) or type(whole['queries']) is not int or
                            whole['queries'] != counts[cadence_key] + extra_count or
                            whole.get('interveningExactQueries') != 1 or
                            not nonnegative_measurement(whole['cpuMs']) or
                            whole['cpuMs'] + 1e-6 < cadence['cpuMs'] + extension['cpuMs'] or
                            type(whole['cycles']) is not int or
                            whole['cycles'] < cadence['cycles'] + extension['cycles']):
            raise ValueError('CPU interaction chain does not contain both windows.')

    evidence = {}
    for (case, arm, role), samples in windows.items():
        data = evidence.setdefault(case, {}).setdefault(role, {})
        data[arm] = dict(processes=len(samples), minimumCpuMs=min(row['cpuMs'] for row in samples),
                         cpuPerChangeP50=distribution(row['cpuMs'] / row['queries'] for row in samples)['p50'],
                         cyclesPerChangeP50=distribution(row['cycles'] / row['queries'] for row in samples)['p50'])
    return evidence


def analyze(plan, result, mode='calibration'):
    repeatability = mode == 'calibration'
    expected_policy = CALIBRATION_POLICY if repeatability else None
    if (mode not in ('calibration', 'comparison') or plan['mode'] != mode or
            not plan['isolatedProcesses'] or plan.get('calibrationPolicy') != expected_policy):
        raise ValueError(f'Expected an isolated {mode}.')
    cases, queries = plan['cases'], result['queries']
    cpu_interaction = plan['cpuInteractionChains']
    extensions = result.get('cpuQueries', [])
    extension_count = plan.get('smallCpuExtension', 0)
    if (type(cpu_interaction) is not bool or type(extension_count) is not int or
            (extension_count != 0 and not 16 <= extension_count <= 2048) or
            (not cpu_interaction and (extension_count or extensions or 'perQueryCpuDiagnostics' in result))):
        raise ValueError('Invalid or unplanned CPU extension policy.')
    pairs = plan['pairs']
    if not cases or type(pairs) is not int or pairs < 2:
        raise ValueError('Expected multiple process pairs and at least one scenario.')
    expected, expected_extensions = set(), set()
    counts = pair_counts(plan)
    for case in cases:
        pairs = counts[case]
        generations = plan['caseGenerations'][case]
        phases = ['cold', 'first', *(['hot'] * (len(generations) - 3)), 'exact']
        for generation, phase in zip(generations, phases, strict=True):
            expected.update((case, pair, generation, phase) for pair in range(pairs))
        if cases[case][0] == 32:
            start = len(generations) - 1
            for generation in range(start, start + extension_count):
                expected_extensions.update((case, pair, generation, 'cpu-extension') for pair in range(pairs))
    if (len(extensions) != len(expected_extensions) * len(VARIANTS) or
            plan.get('expectedCpuQueries', 0) != len(extensions)):
        raise ValueError('Incomplete CPU extension requests.')
    processes = result['processes']
    expected_processes = {(case, pair, variant) for case in cases for pair in range(counts[case]) for variant in VARIANTS}
    if (len(processes) != len(expected_processes) or
            {(p['case'], p['pair'], p['variant']) for p in processes} != expected_processes or
            any(type(p['exit']) is not int or p['exit'] != 0 or p['cleanupErrors'] for p in processes)):
        raise ValueError('The process chains are incomplete.')
    first_arms = {}
    for process in processes:
        first_arms.setdefault((process['case'], process['pair']), process['variant'])
    host_idle = host_cpu_idle_by_chain(plan, processes)
    groups, matched, matched_extensions = defaultdict(list), defaultdict(dict), defaultdict(dict)
    invalid_check_times = 0
    for index, query in enumerate(chain(queries, extensions)):
        case, pair, generation, phase, variant = (
            query[name] for name in ('case', 'pair', 'generation', 'phase', 'variant'))
        key = (case, pair, generation, phase)
        is_extension = index >= len(queries)
        target = matched_extensions if is_extension else matched
        expected_keys = expected_extensions if is_extension else expected
        if key not in expected_keys or variant not in VARIANTS or variant in target[key]:
            raise ValueError('Unexpected or duplicate request in the timing run.')
        if (not nonnegative_measurement(query['ms']) or query['ms'] == 0 or
                not nonnegative_measurement(query['cpuMs']) or
                type(query['cycles']) is not int or query['cycles'] < 0):
            raise ValueError('Invalid wire or CPU measurement in the timing run.')
        target[key][variant] = query
        if not is_extension:
            invalid_check_times += sample(query)['outsideReportedCheckMs'] is None
            groups[case, phase, variant].append(query)
    if len(matched) != len(expected) or any(len(pair) != len(VARIANTS) for pair in matched.values()):
        raise ValueError('The timing run is missing matched requests.')
    if (len(matched_extensions) != len(expected_extensions) or
            any(len(pair) != len(VARIANTS) for pair in matched_extensions.values())):
        raise ValueError('The timing run is missing matched CPU extension requests.')
    if any(response_facts(pair['baseline']) != response_facts(pair['candidate'])
           for cohort in (matched, matched_extensions) for pair in cohort.values()):
        raise ValueError('Responses differ between matched requests.')

    cpu_windows = cpu_chain_evidence(processes, queries, extensions) if cpu_interaction else None
    ratios = {int(k): v for k, v in plan['declarationRatios'].items()}
    summary, gates = evaluate(queries + extensions, cases, ratios, processes if cpu_interaction else None,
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
        rows, tails = {}, {}
        for variant in VARIANTS:
            ranked = sorted(groups[case, phase, variant], key=lambda q: q['ms'])
            rank = math.ceil(len(ranked) * quantile)
            rows[variant] = sample(ranked[rank - 1])
            tails[variant] = wire_tail(ranked, gate['limit'], rank)
            rows[variant]['firstArmInPair'] = first_arms[case, rows[variant]['pair']]
            if host_idle:
                rows[variant]['hostIdlePercentDuringProcess'] = host_idle[case, rows[variant]['pair'], variant]
        pairs_for_gate = [matched[case, q['pair'], q['generation'], phase]
                          for q in groups[case, phase, 'baseline']]
        by_order = {arm: paired_shifts(pair for pair in pairs_for_gate
                                      if first_arms[case, pair['baseline']['pair']] == arm)
                    for arm in VARIANTS}
        failures.append(dict(gate=gate, samples=rows, tails=tails, pairedShifts=paired_shifts(pairs_for_gate),
                             pairedShiftsByFirstArm=by_order))
    same_work = sum(work_counters(pair['baseline']) == work_counters(pair['candidate'])
                    for pair in matched.values())
    report = dict(requests=len(queries), processes=len(processes), matchedRequests=len(matched),
                  matchingWorkCounterPairs=same_work, unavailableCheckTimeSamples=invalid_check_times,
                  failedGates=len(failed), failedWireGates=failures, failedCpuGates=cpu_failures)
    report['hotCpuSamples'] = {
        case: dict(observedStepMs=observed_cpu_step_ms(chain.from_iterable(
            groups[case, 'hot', arm] for arm in VARIANTS)),
            **{arm: hot_cpu_samples(groups[case, 'hot', arm]) for arm in VARIANTS})
        for case in cases}
    if cpu_interaction:
        _, short_gates = evaluate(queries, cases, ratios, repeatability=repeatability)
        diagnostics = [gate for gate in short_gates if gate['name'].endswith('/hot/cpuP50')]
        if result['perQueryCpuDiagnostics'] != diagnostics:
            raise ValueError('Per-query CPU diagnostics disagree with the ordinary requests.')
        report['cpuInteractionChains'] = dict(
            windows=cpu_windows, gates=[gate for gate in gates if 'cpu' in gate['name'].lower()],
            perQueryCpuDiagnostics=diagnostics, extensionRequests=len(extensions),
            matchedExtensionRequests=len(matched_extensions),
            matchingExtensionWorkCounterPairs=sum(work_counters(pair['baseline']) == work_counters(pair['candidate'])
                                                  for pair in matched_extensions.values()))
    return report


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
