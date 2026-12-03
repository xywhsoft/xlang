"""Validate and summarize one mixed xlang/C benchmark run."""

import argparse
import json
from pathlib import Path
import statistics


CASES = ('fixed_range', 'native_bytes_scan', 'short_var_text', 'private_i64_array')
MODES = ('c', 'xlang')


def operations(case, count):
    if case == 0:
        return (count + 2) // 3
    return count * (257, 1, 16)[case - 1]


def summarize(path):
    samples = {}
    memory = {}
    for line in path.read_text(encoding='utf-8-sig').splitlines():
        fields = line.split()
        if not fields or fields[0] not in ('sample', 'counts'):
            continue
        tag, case, mode, *values = fields
        case, mode = int(case), int(mode)
        values = list(map(int, values))
        if not (0 <= case < len(CASES) and 0 <= mode < len(MODES)):
            raise ValueError(f'invalid workload or mode: {line}')
        if tag == 'sample':
            round_id, count, ticks, frequency, checksum = values
            key = (case, round_id)
            pair = samples.setdefault(key, {})
            if mode in pair or not (count > 0 and ticks >= 0 and frequency > 0):
                raise ValueError(f'invalid or duplicate sample: {line}')
            pair[mode] = (count, checksum, ticks * 1e9 / frequency / operations(case, count))
        else:
            allocated, freed, reallocated, live, live_bytes = values
            key = (case, mode)
            if key in memory or allocated != freed or live or live_bytes:
                raise ValueError(f'duplicate sample or unbalanced memory: {line}')
            memory[key] = dict(count=256, allocations=allocated, frees=freed, reallocations=reallocated)

    results = {}
    for case, name in enumerate(CASES):
        values = {mode: [] for mode in MODES}
        for round_id in range(9):
            pair = samples.get((case, round_id), {})
            if set(pair) != {0, 1} or pair[0][:2] != pair[1][:2]:
                raise ValueError(f'missing sample or mismatched input/checksum: {name}, round {round_id}')
            for mode, label in enumerate(MODES):
                values[label].append(pair[mode][2])
        medians = {mode: statistics.median(times) for mode, times in values.items()}
        results[name] = dict(
            medianNs=medians,
            xlangOverC=medians['xlang'] / medians['c'],
            samplesNs=values,
            memory={label: memory[case, mode] for mode, label in enumerate(MODES) if (case, mode) in memory},
        )
    return results


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('samples', type=Path)
    args = parser.parse_args()
    print(json.dumps(summarize(args.samples), indent=2))
