"""Run the Windows x64 analysis matrix for a verified IDE/LSP candidate."""
from __future__ import annotations

import argparse
import itertools
import json
import math
import os
from pathlib import Path
import re
from statistics import median
import subprocess
import sys
from tempfile import NamedTemporaryFile

from benchmark_lsp_analysis import (CALIBRATION_POLICY, CACHED_CHECK_P50_LIMIT_MS, HOST_CPU_TIME_POLICY,
                                    Counters, evaluate, sha, summarize, validate_affinity_options, work_counters)
from lsp_functional_resume import load_prefix, pair_counts, planned_pairs, validate_small_pairs, verify_resume
from lsp_profile_inputs import runtime_programs

ROOT = Path(__file__).resolve().parents[2]
BENCHMARK = Path(__file__).with_name('benchmark_lsp_analysis.py')
BASELINE_FILES = ('xl.exe', 'xl.dll', 'xlc.dll', 'xge.dll', 'xlang_ide_xge.dll', 'xlang_ide.exe', 'xlang-ls.exe')
ANALYSIS_BASELINE_FILES = ('xl.exe', 'xl.dll', 'xlc.dll', 'xge.dll', 'xlang-ls.exe')
CANDIDATE_FILES = ('xlang_ide.exe', 'xlang_ide_xge.dll', 'xlang-ls.exe', 'gui-candidate-build-inputs.json')
FUNCTIONS = (32, 512)
TOPOLOGIES = ('single', 'imported')
EDITS = ('literal', 'declaration', 'trailing-comment')
GENERATIONS = 14
VARIANTS = ('baseline', 'candidate')
GATE_SUFFIXES = ('cold/wireP50', 'first/wireP50', 'hot/wireP50', 'hot/wireP95',
                 'hot/cpuP50', 'exact/wireP50', 'exact/absoluteP50', 'privateExtra')


def require(condition, message):
    if not condition:
        raise ValueError(message)


def read_json(path):
    return json.loads(path.read_text(encoding='utf-8-sig'))


def verify_files(directory, expected, names):
    for name in names:
        path = directory / name
        require(sha(path) == expected.get(name), f'Artifact differs from the candidate report: {path}')


def verify_candidate(report_path, runtime, candidate_directory=None, *, analysis_only=False):
    report_digest = sha(report_path)
    report = read_json(report_path)
    require(isinstance(report, dict) and report.get('platform') == 'win_x64',
            'The candidate report must be for win_x64.')
    candidate = (candidate_directory or ROOT / report['candidateDirectory']).resolve(strict=True)
    baseline_hashes = report['liveReleaseAfter']
    candidate_hashes = report['candidate']
    verify_files(runtime, baseline_hashes, ANALYSIS_BASELINE_FILES if analysis_only else BASELINE_FILES)
    verify_files(candidate, candidate_hashes, CANDIDATE_FILES)
    build = read_json(candidate / 'gui-candidate-build-inputs.json')
    require(build['languageServerSha256'] == candidate_hashes['xlang-ls.exe'] and
            build['outputs']['xlang_ide'] == candidate_hashes['xlang_ide.exe'] and
            build['runtimeLibrary']['sdkDllSha256'] == candidate_hashes['xlang_ide_xge.dll'] and
            build['cLspEnabled'] is False, 'The build receipt does not bind the candidate IDE, SDK and server.')
    require(sha(report_path) == report_digest, 'Candidate report changed during verification.')
    return report, report_digest, candidate


def nonnegative_measurement(value):
    return (type(value) is int or type(value) is float and math.isfinite(value)) and value >= 0


def record_benchmark_failure(receipt, plan, result):
    error = result.get('error', 'Benchmark did not finish.')
    receipt.update(status='benchmark-failed', error=error,
                   queries=len(result['queries']), processes=len(result['processes']))
    # The driver checks memory again after validating the resume evidence.
    # If that admission fails, a retained prefix supplies no new measurements.
    readings = result['resumeAdmission'] if plan.get('resumeFrom') else result['resources']
    if not error.startswith('ResourceFloorError(') or not readings:
        return
    initial = readings[0]
    floor = plan['initialHeadroomGiB']
    amounts = (initial['availableCommit'], initial['availablePhysical'])
    if (initial['phase'] == 'initial' and initial['requiredGiB'] == floor and
            all(type(value) is int and value >= 0 for value in amounts) and min(amounts) < floor * 2**30):
        receipt.update(status='resource-preflight', benchmarkPreflight=initial)


def audit_pair_headroom(plan, result, expected, floor, functional):
    wait = plan.get('pairHeadroomWaitSeconds', 0)
    require(type(wait) is int and wait >= 0 and not (wait and functional),
            'Invalid benchmark pair headroom policy.')
    if not wait:
        require('pairHeadroom' not in result, 'Unexpected benchmark pair headroom readings.')
        return {}
    readings = result['pairHeadroom']
    groups = itertools.groupby(readings, key=lambda row: (row['case'], row['pair']))
    seen = []
    for key, rows in groups:
        seen.append(key)
        qualified = False
        for row in rows:
            amounts = [row['availablePhysical'], row['availableCommit']]
            require(type(row['pair']) is int and row['phase'] == 'pair-admission' and row['requiredGiB'] == floor
                    and all(type(value) is int and value >= 0 for value in amounts),
                    'Invalid benchmark pair headroom reading.')
            require(not qualified, 'Each pair must start on its first qualified reading.')
            qualified = min(amounts) >= floor * 2**30
        require(qualified, 'Each pair must start on its first qualified reading.')
    require(seen == expected, 'Missing or unordered benchmark pair headroom readings.')
    return dict(pairHeadroomWaitSeconds=wait, pairHeadroomReadings=len(readings))


def audit_affinity(plan, result):
    settings = plan.get('cpuAffinity', {})
    server, client = settings.get('serverMask'), settings.get('clientMask')
    validate_affinity_options(server, client, plan['isolatedProcesses'])
    processes = result['processes']
    if server is None:
        require('driverAffinity' not in result and 'driverAffinityRestored' not in result and
                all(process.get('affinity') is None for process in processes),
                'Unplanned CPU affinity in benchmark evidence.')
        return {}

    driver = result['driverAffinity']
    before, after = driver['before'], driver['after']
    system = before['systemMask']
    original = before['processMask']
    require(type(system) is int and system > 0 and (server | client) & ~system == 0 and
            type(original) is int and original > 0 and original & ~system == 0 and
            after == dict(processMask=client, systemMask=system) and result['driverAffinityRestored'] is True,
            'Driver CPU affinity did not match the plan or was not restored.')
    expected = dict(before=dict(processMask=client, systemMask=system),
                    after=dict(processMask=server, systemMask=system))
    require(all(process.get('affinity') == expected for process in processes),
            'Language-server CPU affinity did not match the plan.')
    return dict(cpuAffinity=dict(serverMask=server, clientMask=client, systemMask=system))


def audit_plan(plan, mode, pairs, images):
    cases = {f'{count}-{topology}-{edit}': [count, topology, edit]
             for count, topology, edit in itertools.product(FUNCTIONS, TOPOLOGIES, EDITS)}
    functional = mode == 'functional-only'
    initial = 3 if functional else 5
    generations = [*range(GENERATIONS), GENERATIONS - 1]
    require(plan['mode'] == mode and plan['isolatedProcesses'] is True and
            plan['cases'] == cases and plan['pairs'] == pairs and plan['generations'] == generations and
            plan['backgroundWorkspaceSymbols'] is False and plan['expectedCpuQueries'] == 0 and
            plan['resourceFloorGiB'] == 3 and plan['initialHeadroomGiB'] == initial and
            plan['declarationRatios'] == {'32': 1.05, '512': 1.05},
            'Benchmark plan does not describe the requested matrix.')
    if 'calibrationPolicy' in plan:
        require(mode == 'calibration' and plan['calibrationPolicy'] == CALIBRATION_POLICY,
                'Unknown or inapplicable calibration policy.')
    if 'smallPairs' in plan:
        pair_counts(plan)
        require(plan['caseGenerations'] == dict.fromkeys(cases, generations) and
                plan['idleBetweenGenerationsMs'] == 0 and plan['cpuInteractionChains'] is False and
                (mode != 'calibration' or 'calibrationPolicy' in plan),
                'Extra pairs must preserve the standard cadence and calibration policy.')
    for path, digest in images.items():
        require(plan['protected'].get(str(path)) == digest, f'Wrong benchmark program: {path}')
    return cases, functional, initial, generations


def host_cpu_idle_by_chain(plan, processes):
    if 'hostCpuTimePolicy' not in plan:
        require(all('hostCpuTime' not in process for process in processes), 'Unplanned host CPU time evidence.')
        return {}
    require(plan['hostCpuTimePolicy'] == HOST_CPU_TIME_POLICY and plan['mode'] != 'functional-only',
            'Unknown or inapplicable host CPU time policy.')
    idle_percent = {}
    fields = ('idle', 'kernel', 'user')
    for process in processes:
        sample = process.get('hostCpuTime', {})
        require(isinstance(sample, dict), 'Invalid host CPU time sample.')
        before, after = sample.get('before'), sample.get('after')
        require(all(isinstance(reading, dict) and all(type(reading.get(name)) is int and reading[name] >= 0
                    for name in fields) for reading in (before, after)), 'Missing or invalid host CPU time sample.')
        idle, kernel, user = (after[name] - before[name] for name in fields)
        # GetSystemTimes includes idle time in its kernel counter.
        total = kernel + user
        require(0 <= idle <= kernel and user >= 0, 'Inconsistent host CPU time deltas.')
        chain = process['case'], process['pair'], process['variant']
        idle_percent[chain] = (100 * idle / total) if total else None
    return idle_percent


def audit_matrix(plan, result, mode, pairs, returncode, images):
    cases, functional, initial, generations = audit_plan(plan, mode, pairs, images)
    schedule = planned_pairs(plan)
    headroom = audit_pair_headroom(plan, result, schedule, initial, functional)
    chains = {(case, pair, variant) for case, pair in schedule for variant in VARIANTS}
    processes = result['processes']
    require(len(processes) == plan['expectedProcesses'] == len(chains) and
            {(p['case'], p['pair'], p['variant']) for p in processes} == chains and
            all(type(p['exit']) is int and p['exit'] == 0 and not p['cleanupErrors'] for p in processes),
            'Missing or unsuccessful benchmark process chain.')
    affinity = audit_affinity(plan, result)
    host_idle = host_cpu_idle_by_chain(plan, processes)
    host_cpu = {}
    if host_idle:
        idle = [value for value in host_idle.values() if value is not None]
        host_cpu['hostCpuTime'] = dict(policy=HOST_CPU_TIME_POLICY, samples=len(host_idle),
                                       belowClockResolution=len(host_idle) - len(idle),
                                       minimumIdlePercent=min(idle, default=None),
                                       medianIdlePercent=median(idle) if idle else None,
                                       maximumIdlePercent=max(idle, default=None))
    queries = result['queries']
    steps = [(step, 'cold' if step == 0 else 'first' if step == 1 else 'hot')
             for step in range(GENERATIONS)]
    steps.append((GENERATIONS - 1, 'exact'))
    expected = []
    resource_keys = [('initial',)]
    for process in processes:
        chain = (process['case'], process['pair'], process['variant'])
        expected.extend((*chain, *step) for step in steps)
        resource_keys.append(('process', *chain))
        resource_keys.extend(('query', *chain, generation, phase == 'exact') for generation, phase in steps)
    require(len(queries) == plan['expectedQueries'] == len(expected) and
            [(q['case'], q['pair'], q['variant'], q['generation'], q['phase']) for q in queries] == expected
            and not result['cpuQueries'], 'Missing or duplicate benchmark queries.')
    resources = result['resources']
    require(len(resources) == len(resource_keys), 'Incomplete benchmark resource readings.')
    for index, (row, key) in enumerate(zip(resources, resource_keys, strict=True)):
        fields = ('phase', 'case', 'pair', 'variant', 'generation', 'repeat')[:len(key)]
        floor = initial if index == 0 else 3
        require(tuple(row[field] for field in fields) == key and row['requiredGiB'] == floor and
                all(type(row[name]) is int and row[name] >= floor * 2**30
                    for name in ('availableCommit', 'availablePhysical')),
                'Incomplete or insufficient benchmark resource readings.')

    answers = {}
    control_work = {}
    for query in queries:
        require(all(nonnegative_measurement(query[key]) for key in ('ms', 'cpuMs')) and query['ms'] > 0 and
                all(type(value) is int and value >= 0 for value in (query['cycles'], query['memory']['private'])),
                'Invalid benchmark measurement.')
        answer = query['result']
        analysis = answer['analysis']
        topology = cases[query['case']][1]
        version = query['generation'] + 1 if topology == 'single' else 1
        require(answer['ok'] is True and answer['count'] == 0 and answer['semanticDefinitions'] and
                answer['version'] == version and answer['analysisContext']['epoch'] == 1 and
                analysis['workerThreadId'] != analysis['captureThreadId'], 'Invalid native check response.')
        facts = {key: value for key, value in answer.items() if key not in ('analysis', 'durationMs')}
        key = (query['case'], query['generation'], query['phase'])
        require(facts == answers.setdefault(key, facts), 'Benchmark responses differ across equivalent requests.')
        if mode == 'calibration':
            # The two processes run the same binary. A cache miss in only one
            # arm is a different workload even if the visible results agree.
            # Keep only unmatched requests, including for reversed pairs.
            control_key = (*key, query['pair'])
            peer = control_work.pop(control_key, None)
            if peer is None:
                control_work[control_key] = query
            else:
                require(work_counters(peer) == work_counters(query),
                        f'Calibration analysis work differs in {control_key}.')
    require(not control_work, 'Incomplete calibration work pairs.')

    gates = result['gates']
    repeatability = 'calibrationPolicy' in plan
    expected_names = set() if functional else {f'{case}/{metric}' for case in cases for metric in GATE_SUFFIXES
                                               if not repeatability or metric != 'exact/absoluteP50'}
    require(len(gates) == len(expected_names) and {g['name'] for g in gates} == expected_names and
            all(type(g['passed']) is bool for g in gates), 'Missing or duplicate benchmark gates.')
    if functional:
        summary, calculated = summarize(queries, cases), []
    else:
        summary, calculated = evaluate(queries, cases, {int(count): ratio for count, ratio in plan['declarationRatios'].items()},
                                       repeatability=repeatability)
    require(gates == calculated and result['summary'] == summary, 'Benchmark gates or summary differ from measured queries.')
    failures = [g['name'] for g in calculated if not g['passed']]
    failed_status = 'calibration-failed' if mode == 'calibration' else 'gates-failed'
    require(result['failedGates'] == len(failures) and result['status'] == (failed_status if failures else 'passed') and
            returncode == (2 if failures else 0), 'Benchmark exit and reported status disagree.')
    status = ('functional-results-passed' if functional else
              failed_status if failures else 'calibration-passed' if mode == 'calibration' else
              'performance-matrix-passed')
    diagnostics = {}
    if 'smallPairs' in plan:
        require([(p['case'], p['pair'], p['variant']) for p in processes] ==
                [(case, pair, arm) for case, pair in schedule for arm in VARIANTS[::1 if pair % 2 == 0 else -1]],
                'Expanded sampling must alternate complete process pairs in the planned order.')
        diagnostics['smallPairs'] = plan['smallPairs']
    if repeatability:
        diagnostics.update(calibrationPolicy=CALIBRATION_POLICY, cachedP50OverBudget=[
            dict(case=case, variant=variant, p50=data['exact'][variant]['ms']['p50'])
            for case, data in summary.items() for variant in VARIANTS
            if data['exact'][variant]['ms']['p50'] > CACHED_CHECK_P50_LIMIT_MS])
    return dict(status=status, performanceMatrixPassed=status == 'performance-matrix-passed',
                caseCount=len(cases), queries=len(queries), processes=len(processes),
                gateCount=len(gates), failedGates=failures,
                minimumAvailableCommitGiB=min(row['availableCommit'] for row in
                    itertools.chain(resources, result.get('resumeAdmission', []))) / 2**30,
                **headroom, **affinity, **host_cpu, **diagnostics)


def capture_checkpoint(args):
    output = args.output.resolve(strict=True)
    release = (ROOT / 'release').resolve(strict=True)
    runtime = (release / 'win_x64').resolve(strict=True)
    require(not output.is_relative_to(release), 'Place checkpoint evidence outside release/.')
    require(not (output / 'qualification.json').exists() and not (output / 'benchmark/result.json').exists(),
            'Checkpoint recovery requires a run without a terminal report.')
    report_path = args.candidate_report.resolve(strict=True)
    report, report_digest, _ = verify_candidate(report_path, runtime, args.candidate_dir, analysis_only=True)
    benchmark = output / 'benchmark'
    plan_path = benchmark / 'plan.json'
    plan_sha = sha(plan_path)
    plan = read_json(plan_path)
    baseline = runtime / 'xlang-ls.exe'
    images = {baseline: report['liveReleaseAfter'][baseline.name]}
    comparison = baseline
    if args.mode != 'calibration':
        aliases = [Path(path) for path in plan['protected']
                   if Path(path).parent == runtime and re.fullmatch(r'\.lsp-profile-[0-9a-f]{32}\.exe', Path(path).name)]
        require(len(aliases) == 1, 'Expected a single benchmark candidate alias.')
        comparison = aliases[0]
        images[comparison] = report['candidate'][baseline.name]
    audit_plan(plan, args.mode, args.pairs, images)
    require(plan.get('smallPairs') == args.small_pairs, 'Checkpoint sampling differs from the requested matrix.')
    helper = Path(__file__).with_name('lsp_functional_resume.py')
    require(str(BENCHMARK) in plan['protected'], 'Missing benchmark driver identity.')
    for path, digest in plan['protected'].items():
        # The verifier can change to support a retained format. The original
        # driver, fixtures, binaries and other tooling remain pinned.
        if Path(path) != helper:
            require(sha(Path(path)) == digest, f'Changed checkpoint input: {path}')
    # A killed runner leaves no command receipt. Reconstruct the arguments
    # used by the existing resume verifier from the protected benchmark plan.
    command = [str(BENCHMARK), '--baseline', str(baseline), '--candidate', str(comparison), '--output', str(benchmark)]
    if args.small_pairs is not None:
        command += ['--small-pairs', str(args.small_pairs)]
    previous = plan.get('resumeFrom')
    if previous:
        flag = '--resume-functional' if args.mode == 'functional-only' else '--resume-performance'
        command.extend((flag, previous['path']))
    checkpoint_sha = sha(benchmark / 'checkpoint.jsonl')
    receipt = dict(schema=1, mode=args.mode, status='checkpoint-interrupted', inputsVerified=True,
                   performanceMatrixPassed=False, candidateReport=str(report_path), candidateReportSha256=report_digest,
                   installedHashes=report['liveReleaseAfter'], candidateHashes=report['candidate'],
                   baselineVersion=report['installedVersion'], candidateVersion=report['candidateVersion'],
                   planSha256=plan_sha, checkpointSha256=checkpoint_sha, command=command, reconstructedCommand=True,
                   verifiedBaselineFiles=list(ANALYSIS_BASELINE_FILES))
    path = output / 'checkpoint-recovery.json'
    with NamedTemporaryFile(mode='w', encoding='utf-8', newline='\n', dir=output, delete=False) as stream:
        pending = Path(stream.name)
        json.dump(receipt, stream, indent=2)
        stream.write('\n')
    try:
        reference, _, _, prefix = load_prefix(pending)
        pending.rename(path)
    finally:
        pending.unlink(missing_ok=True)
    print(json.dumps(dict(path=str(path), retainedProcesses=reference['retainedProcesses'],
                          retainedQueries=len(prefix['queries']))))
    return 0


def run(args):
    output = args.output.resolve()
    runtime = (ROOT / 'release/win_x64').resolve(strict=True)
    require(not output.is_relative_to((ROOT / 'release').resolve()), 'Place benchmark evidence outside release/.')
    output.mkdir(parents=True, exist_ok=False)
    receipt = dict(schema=1, mode=args.mode, status='failed', performanceMatrixPassed=False, preflight=[])
    try:
        report_path = args.candidate_report.resolve(strict=True)
        # The measured processes use the installed compiler and language
        # server. Paired GUI and package validation use the full default scope.
        report, report_digest, candidate = verify_candidate(report_path, runtime, args.candidate_dir,
                                                            analysis_only=True)
        baseline_hashes = report['liveReleaseAfter']
        candidate_hashes = report['candidate']
        receipt.update(candidateReport=str(report_path), candidateReportSha256=report_digest,
                       baselineVersion=report['installedVersion'], candidateVersion=report['candidateVersion'],
                       installedHashes=baseline_hashes, candidateHashes=candidate_hashes, inputsVerified=True,
                       verifiedBaselineFiles=list(ANALYSIS_BASELINE_FILES))
        functional = args.mode == 'functional-only'
        try:
            Counters().qualify(receipt['preflight'], 3 if functional else 5, phase='initial')
        except RuntimeError as error:
            receipt.update(status='resource-preflight', error=str(error))
            return 3

        baseline = runtime / 'xlang-ls.exe'
        programs = {}
        if args.mode != 'calibration':
            programs['server'] = {'path': str(candidate / baseline.name), 'sha256': candidate_hashes[baseline.name]}
        matrix = output / 'benchmark'
        temp = output / 'tmp'
        temp.mkdir()
        env = dict(os.environ, TEMP=str(temp), TMP=str(temp))
        with runtime_programs(programs, runtime) as active:
            comparison = Path(active['server']['path']) if active else baseline
            command = [sys.executable, '-X', 'utf8', '-B', str(BENCHMARK), '--baseline', str(baseline),
                       '--candidate', str(comparison), '--output', str(matrix), '--pairs', str(args.pairs),
                       '--isolated-processes', '--generations', str(GENERATIONS), '--functions', '32,512',
                       '--topologies', 'single,imported', '--edits', ','.join(EDITS),
                       '--background-workspace-symbols', 'off']
            if args.mode == 'calibration':
                command.append('--calibrate')
            elif functional:
                command += ['--functional-only', '--initial-available-gib', '3']
            if args.small_pairs is not None:
                command += ['--small-pairs', str(args.small_pairs)]
            if args.resume_functional:
                command += ['--resume-functional', str(args.resume_functional.resolve(strict=True))]
            if args.resume_performance:
                command += ['--resume-performance', str(args.resume_performance.resolve(strict=True))]
            if args.pair_headroom_wait_seconds:
                command += ['--pair-headroom-wait-seconds', str(args.pair_headroom_wait_seconds)]
            if args.server_cpu_mask is not None:
                command += ['--server-cpu-mask', hex(args.server_cpu_mask), '--client-cpu-mask', hex(args.client_cpu_mask)]
            receipt['command'] = command
            with (output / 'benchmark.log').open('wb') as log:
                proc = subprocess.run(command, cwd=runtime, env=env, stdout=log,
                                      stderr=subprocess.STDOUT, check=False)
            receipt['benchmarkExit'] = proc.returncode

        verify_files(runtime, baseline_hashes, ANALYSIS_BASELINE_FILES)
        verify_files(candidate, candidate_hashes, CANDIDATE_FILES)
        require(sha(report_path) == report_digest, 'Candidate report changed during the test.')
        plan_path, result_path = matrix / 'plan.json', matrix / 'result.json'
        result, plan = read_json(result_path), read_json(plan_path)
        require(plan.get('smallPairs') == args.small_pairs, 'Benchmark sampling differs from the requested matrix.')
        receipt.update(benchmarkStatus=result['status'], planSha256=sha(plan_path), resultSha256=sha(result_path))
        require(Path(result['plan']).resolve() == plan_path and result['planSha256'] == receipt['planSha256'],
                'Benchmark result does not bind its plan.')
        if result['status'] == 'failed':
            record_benchmark_failure(receipt, plan, result)
            return 3
        images = {baseline: baseline_hashes[baseline.name]}
        if programs:
            images[comparison] = candidate_hashes[baseline.name]
        verify_resume(plan, result, command, receipt)
        receipt.update(audit_matrix(plan, result, args.mode, args.pairs, proc.returncode, images))
        return proc.returncode
    except (OSError, ValueError, KeyError, TypeError) as error:
        receipt.update(status='invalid-evidence', error=str(error))
        return 3
    finally:
        (output / 'qualification.json').write_text(json.dumps(receipt, indent=2) + '\n', encoding='utf8')
        print(json.dumps({key: receipt[key] for key in ('mode', 'status', 'performanceMatrixPassed', 'error')
                          if key in receipt}), flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--candidate-report', type=Path, required=True)
    parser.add_argument('--candidate-dir', type=Path, help='Location of the same hashed candidate files after restoration.')
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--mode', choices=('comparison', 'calibration', 'functional-only'), default='comparison')
    parser.add_argument('--pairs', type=int, default=4)
    parser.add_argument('--small-pairs', type=int,
                        help='Increase only the 32-function process pairs (even, up to 128).')
    resume = parser.add_mutually_exclusive_group()
    resume.add_argument('--resume-functional', type=Path,
                        help='Use complete chains from an interrupted functional qualification or checkpoint.')
    resume.add_argument('--resume-performance', type=Path,
                        help='Use complete pairs from an interrupted performance qualification or checkpoint.')
    resume.add_argument('--capture-checkpoint', action='store_true',
                        help='Verify the stopped run at --output and save a checkpoint recovery receipt there.')
    parser.add_argument('--pair-headroom-wait-seconds', type=int, default=0,
                        help='Wait before each performance pair for the same 5 GiB startup headroom.')
    parser.add_argument('--server-cpu-mask', type=lambda value: int(value, 0),
                        help='Optional affinity for the language-server processes, e.g. 0xf0.')
    parser.add_argument('--client-cpu-mask', type=lambda value: int(value, 0),
                        help='Disjoint affinity for the benchmark driver, e.g. 0x300.')
    args = parser.parse_args()
    if os.name != 'nt' or not 2 <= args.pairs <= 32:
        parser.error('Use Windows and 2..32 process pairs per case.')
    if args.pair_headroom_wait_seconds < 0 or (args.pair_headroom_wait_seconds and args.mode == 'functional-only'):
        parser.error('Pair headroom waiting requires a positive budget and a performance mode.')
    if args.resume_functional and args.mode != 'functional-only':
        parser.error('Resume is available for functional-only mode.')
    if args.resume_performance and args.mode == 'functional-only':
        parser.error('Performance resume requires comparison or calibration mode.')
    try:
        if args.small_pairs is not None:
            validate_small_pairs(args.pairs, args.small_pairs, args.mode, True)
        validate_affinity_options(args.server_cpu_mask, args.client_cpu_mask, True)
        return capture_checkpoint(args) if args.capture_checkpoint else run(args)
    except (OSError, ValueError, KeyError, TypeError) as error:
        parser.error(str(error))


if __name__ == '__main__':
    sys.exit(main())
