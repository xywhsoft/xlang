"""Sample real static XGE workloads in a single mixed C/xlang executable."""
from pathlib import Path
import argparse
import hashlib
import json
import random
import statistics
import subprocess


# Values are per-call counts. Every mode of an operation must agree exactly.
CASES = {
    'id': (0, 400_000, 7, {0: 'native_c', 1: 'checked_c', 2: 'xlang', 3: 'one_scope'}),
    'bounds': (1, 12_000, 73, {0: 'native_c', 1: 'checked_c', 2: 'xlang', 3: 'one_scope'}),
    'shape_lifetime': (2, 25_000, 1, {0: 'native_c', 1: 'checked_c', 2: 'xlang_local', 4: 'xlang_return'}),
    'svg_return': (3, 4_000, 460, {0: 'c_adopt', 1: 'c_copy', 2: 'xlang_local', 4: 'xlang_return', 5: 'xlang_var'}),
    'svg_bytes_return': (4, 4_000, 383, {2: 'xlang_local', 4: 'xlang_return'}),
    'local_id_write_read': (5, 400_000, 9, {0: 'native_c', 2: 'xlang'}),
    'bytes_scan': (7, 40_000, 18_857, {2: 'xlang'}),
}


def sha(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--program', type=Path, required=True)
    parser.add_argument('--out', type=Path, required=True)
    parser.add_argument('--rounds', type=int, default=9)
    parser.add_argument('--scale', type=float, default=1)
    parser.add_argument('--short-loops', action='store_true',
                        help='Also measure whole-batch time for 0, 1, 16, and 1024 Shape ID reads')
    parser.add_argument('--static-ownership-c', type=Path,
                        help='Verify optimized static ownership in the saved module.c and allocation counts')
    args = parser.parse_args()
    if args.rounds < 3 or args.scale <= 0:
        parser.error('Use at least three rounds and a positive scale')
    program, out = args.program.resolve(), args.out.resolve()
    digest = sha(program)
    out.mkdir(parents=True, exist_ok=False)
    rng = random.Random(20261130)
    rows = []
    counters = {}

    def run(name, mode, count, qualifier):
        operation, _, expected, modes = CASES[name]
        command = [str(program), str(operation), str(mode), str(count), qualifier]
        result = subprocess.run(command, cwd=out, text=True, capture_output=True, timeout=120)
        if result.returncode or result.stderr:
            raise RuntimeError(f'{command}: {result.returncode}\n{result.stdout}\n{result.stderr}')
        output = dict((fields[0], list(map(int, fields[1:]))) for fields in
                      (line.split() for line in result.stdout.splitlines()) if fields)
        ticks, frequency, check = output['sample']
        if ticks < 0 or frequency <= 0 or check != expected * count:
            raise RuntimeError(f'{command}: invalid timing or checksum {output}')
        row = dict(workload=name, mode=modes[mode], count=count, checksum=check,
                   ticks=ticks, frequency=frequency, nsPerBatch=ticks*1e9/frequency)
        if count:
            row['nsPerOperation'] = row['nsPerBatch']/count
        if qualifier == 'counts':
            alloc, free, realloc, live, size = output['counts']
            if live != 0 or size != 0 or alloc != free:
                raise RuntimeError(f'{command}: unbalanced allocations {output}')
            return dict(count=count, allocation=alloc, free=free, reallocation=realloc,
                        liveCountDelta=live, liveBytesDelta=size)
        return row

    for name, (_, _, _, modes) in CASES.items():
        counters[name] = {tag: run(name, mode, 256, 'counts') for mode, tag in modes.items()}
    svg = counters['svg_return']
    for mode in ('c_adopt', 'xlang_local', 'xlang_return'):
        if svg[mode]['allocation'] != svg[mode]['count']:
            raise RuntimeError(f'{mode}: SVG adoption should allocate once per export: {svg[mode]}')
    svg_bytes = counters['svg_bytes_return']
    for mode in ('xlang_local', 'xlang_return'):
        row = svg_bytes[mode]
        allocations = 1 if args.static_ownership_c else 2
        if row['allocation'] != allocations * row['count']:
            raise RuntimeError(f'{mode}: expected {allocations} allocations per export: {row}')
    if args.static_ownership_c:
        generated = args.static_ownership_c.read_text(encoding='utf-8')
        for fragment in ('xl6ForeignViewReadLoopStepV1(&native_view_0,',
                         'if (!leaf_failed && !xl6ForeignViewReadLoopPendingInlineV1(&native_read_queues))',
                         'xl6ForeignViewReadLoopFinishV2(&native_view_0,',
                         'xl6ForeignViewReadLoopLeaveV1(&native_view_0)',
                         'xl6COutputBytesTakeUnboxedV1(',
                         'xlir_result_bytes_raw',
                         'xl6COutputTextTakeTrustedUtf8V1(',
                         'xrtValueStringTakeTerminated(&moved_text,',
                         'bool text_borrow_',
                         'int leaf_status = xgeShapeExId(',
                         'xlir_result_foreign_raw',
                         ' = xl6ErrorScopeCompleteLeafCleanupV1();',
                         'xgeShapeExDestroy(detached)'):
            if fragment not in generated:
                raise RuntimeError(f'Missing static ownership lowering: {fragment}')
        if svg['xlang_var']['reallocation']:
            raise RuntimeError(f"SVG string boxing unexpectedly reallocated: {svg['xlang_var']}")
        if svg['xlang_var']['allocation'] != 2 * svg['xlang_var']['count']:
            raise RuntimeError(f"SVG var length should allocate only the text and xvalue: {svg['xlang_var']}")
        lifetime = counters['shape_lifetime']
        for mode in ('native_c', 'xlang_local', 'xlang_return'):
            row = lifetime[mode]
            if row['allocation'] != row['count']:
                raise RuntimeError(f'{mode}: expected only the native Shape allocation: {row}')
    # Run one workload at a time. Every round uses all mechanisms with a
    # seeded independent shuffle to spread machine and cache drift.
    summary = {}
    for name, (_, count, _, modes) in CASES.items():
        count = max(1, round(count*args.scale))
        samples = {mode: [] for mode in modes.values()}
        for round_index in range(-2, args.rounds):
            order = list(modes)
            rng.shuffle(order)
            for mode in order:
                row = run(name, mode, count, 'time')
                rows.append(dict(round=round_index, **row))
                if round_index >= 0:
                    samples[modes[mode]].append(row['nsPerOperation'])
        summary[name] = {mode: dict(median=statistics.median(values), minimum=min(values), maximum=max(values),
                                    quartiles=statistics.quantiles(values, n=4, method='inclusive'))
                         for mode, values in samples.items()}
        print(name, {k: round(v['median'], 2) for k, v in summary[name].items()}, flush=True)
    phase_count = max(1, round(25_000*args.scale))
    phase_names = ('native_create', 'native_destroy', 'empty_checked_scope')
    phases = {key: [] for key in phase_names}
    for _ in range(args.rounds):
        result = subprocess.run([str(program), '6', '0', str(phase_count), 'time'],
                                cwd=out, text=True, capture_output=True, check=True, timeout=120)
        header, *fields = result.stdout.split()
        if header != 'lifetime' or result.stderr or len(fields) != 4:
            raise RuntimeError(f'Invalid lifecycle phase sample: {result.stdout} {result.stderr}')
        *ticks, frequency = map(int, fields)
        for key, value in zip(phase_names, ticks):
            phases[key].append(value*1e9/frequency/phase_count)
    phase_medians = {key: statistics.median(samples) for key, samples in phases.items()}
    print('native_lifecycle_phases', {k: round(v, 2) for k, v in phase_medians.items()}, flush=True)
    short = []
    if args.short_loops:
        modes = CASES['id'][3]
        for count in (0, 1, 16, 1024):
            for round_index in range(-2, args.rounds):
                order = list(modes)
                rng.shuffle(order)
                short.extend(dict(round=round_index, **run('id', mode, count, 'time')) for mode in order)
    if sha(program) != digest:
        raise RuntimeError(f'Benchmark executable changed during sampling: {program}')
    report = dict(program=str(program), sha256=digest, rounds=args.rounds, warmupRounds=2, scale=args.scale,
                  summaryNsPerOperation=summary, allocationCounters=counters,
                  nativeLifecyclePhaseCount=phase_count, nativeLifecyclePhaseMedianNs=phase_medians,
                  nativeLifecyclePhaseSamplesNs=phases,
                  samples=rows, shortLoopSamples=short)
    (out/'results.json').write_text(json.dumps(report, indent=2)+'\n', encoding='utf-8')


if __name__ == '__main__':
    main()
