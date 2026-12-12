"""Check typed IR table reuse and measure focused edits over real stdio.

Compare response facts and all non-IR work. Raw, derived and persistent IR
work changes by design, so explicitly validate the candidate's path and retain
the full counters from both images. This is separate from release qualification.
"""
import argparse
import json
from pathlib import Path
import time

from benchmark_lsp_analysis import make_body
from check_completion_frames import distribution
from check_lsp_automatic_diagnostics import AutomaticClient
from check_lsp_module_semantics import checked, initialize
from inspect_lsp_calibration import response_facts, work_counters
from lsp_profile_inputs import digest, runtime_programs


CASES = (
    (32, 'single', 'literal'), (512, 'single', 'literal'),
    (512, 'imported', 'literal'), (512, 'single', 'middle'),
    (512, 'single', 'operator'), (24, 'single', 'short'),
    (32, 'single', 'local'), (512, 'single', 'local'),
    (512, 'imported', 'local'), (32, 'single', 'declaration'),
    (512, 'single', 'declaration'), (512, 'imported', 'declaration'),
)


def expects_shared(edit, step):
    # The first declaration edit inserts a variable. Later edits change only
    # its initializer and an independent arithmetic operand.
    return (edit == 'declaration' and step >= 2 or
            edit in ('literal', 'middle', 'local') and step >= 1)


def program(count, topology, edit, generation):
    if edit == 'short':
        return ''.join(f'func helper_{i}(int value) as int\n return value+{generation if i == 5 else 7}\nend\n'
                       for i in range(count)) + 'func main(...) as int\n return helper_5(4)\nend\n'
    if edit in ('literal', 'declaration'):
        return make_body(count, generation, topology, edit)
    text = make_body(count, 0, topology, 'literal')
    if edit == 'local':
        needle = f'int local = value+{count // 2}\r\n'
        replacement = f'int local = {generation}\r\n'
    elif edit == 'middle':
        needle = f'int local = value+{count // 2}\r\n'
        replacement = f'int local = value+{count // 2 + generation}\r\n'
    else:
        needle = 'return identity(value)+0'
        replacement = 'return identity(value)' + ('-' if generation % 2 else '+') + str(generation)
    if text.count(needle) != 1:
        raise ValueError('shared expression fixture changed')
    return text.replace(needle, replacement)


def check_work(work, expected):
    result = work['lastBuildPersistentIr']
    if result['verified'] != 1 or result['built'] != int(not expected) or (
            result['reused'] != int(expected) or result['tablesShared'] != int(expected)):
        raise ValueError(f'Unexpected final IR path {result}')
    if expected:
        raw = work['irFragments']
        if not (result['nodesCopied'] and 0 < result['keyBytes'] <= result['metadataBytes'] <= 32 * 1024 * 1024):
            raise ValueError(f'Invalid shared storage {result}')
        if (any(raw[k] for k in ('checked', 'captured', 'reused', 'nodesReused')) or
                any(work['irDerived'].values()) or not 0 < raw['bytes'] <= 32 * 1024 * 1024):
            raise ValueError(f'Unexpected raw rebuild {work}')


def measure(folder, case, images, pairs, generations):
    count, topology, edit = case
    folder.mkdir()
    entry = folder / 'main.xl'
    source = folder / 'dep.xl' if topology == 'imported' else entry
    members = list(dict.fromkeys([entry, source]))
    for path in members:
        path.write_bytes(b'// unsaved overlay\n')
    bodies = [program(count, topology, edit, step) for step in range(generations)]
    answers, rows = {}, []
    for pair in range(pairs):
        for side in (reversed(images) if pair % 2 else images):
            client = AutomaticClient(Path(images[side]['path']), folder / 'absent/xl.exe', folder)
            try:
                initialize(client, entry, members, folder, background_workspace_symbols=False)
                if source != entry:
                    client.open(entry, 'import dep\nfunc main(...) as int\n return dep.compute(3)\nend\n', 1)
                for i, body in enumerate(bodies):
                    start = time.perf_counter_ns()
                    (client.change if i else client.open)(source, body, i + 1)
                    value = checked(client, entry, i + 1 if source == entry else 1)
                    elapsed = (time.perf_counter_ns() - start) / 1e6
                    if not value['ok'] or value['count'] or not value['semanticDefinitions']:
                        raise ValueError((case, side, pair, i, value['diagnostics']))
                    query = dict(result=value)
                    counters = work_counters(query)
                    ir = {k: counters.pop(k) for k in ('irFragments', 'irDerived', 'lastBuildPersistentIr')}
                    facts = (response_facts(query), counters)
                    if answers.setdefault(i, facts) != facts:
                        raise ValueError(f'Analysis mismatch {case} {side} {pair} {i}')
                    if side == 'candidate':
                        check_work(ir, expects_shared(edit, i))
                    rows.append(dict(pair=pair, side=side, step=i, ms=elapsed, ir=ir))
            finally:
                error = client.stop()
                if error or client.process.returncode:
                    raise RuntimeError((case, side, client.process.returncode, error))
    raw = folder / 'checks.json'
    raw.write_text(json.dumps(dict(answers=answers, rows=rows), indent=1) + '\n', encoding='utf8')
    phases = {}
    for phase, index in [('cold', 0), ('first', 1), ('hot', 2)]:
        phases[phase] = {side: distribution([r['ms'] for r in rows if r['side'] == side and
                                             min(r['step'], 2) == index]) for side in images}
    return dict(requests=len(rows), sha256=digest(raw), phases=phases)


def recovery(folder, images):
    """Changing an initializer's type must discard the prior successful IR."""
    folder.mkdir()
    entry = folder / 'main.xl'
    entry.write_bytes(b'// unsaved overlay\n')
    answers, rows = {}, []
    bodies = [program(32, 'single', 'local', i) for i in range(7)]
    bodies[2] = bodies[2].replace('int local = 2\r\n', 'int local = "invalid"\r\n')
    for side, image in images.items():
        client = AutomaticClient(Path(image['path']), folder / 'absent/xl.exe', folder)
        try:
            initialize(client, entry, [entry], folder, background_workspace_symbols=False)
            for i, body in enumerate(bodies):
                (client.change if i else client.open)(entry, body, i + 1)
                value = checked(client, entry, i + 1)
                facts = response_facts(dict(result=value))
                if answers.setdefault(i, facts) != facts:
                    raise ValueError(f'Recovery mismatch {side} {i}')
                work = value['analysis']
                if i == 2:
                    if (value['ok'] or not value['count'] or not value['diagnostics'] or
                            any(work['irFragments'].values()) or any(work['lastBuildPersistentIr'].values())):
                        raise ValueError(f'Invalid initializer published stale IR {side}')
                elif not value['ok'] or value['count'] or not value['semanticDefinitions']:
                    raise ValueError((side, i, value['diagnostics']))
                elif side == 'candidate':
                    check_work(work, i == 1 or i >= 4)
                rows.append(dict(side=side, step=i, ir=work['lastBuildPersistentIr']))
        finally:
            error = client.stop()
            if error or client.process.returncode:
                raise RuntimeError((side, client.process.returncode, error))
    raw = folder / 'checks.json'
    raw.write_text(json.dumps(dict(answers=answers, rows=rows), indent=1) + '\n', encoding='utf8')
    return dict(requests=len(rows), sha256=digest(raw))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--server', type=Path, required=True)
    parser.add_argument('--baseline', type=Path, required=True)
    parser.add_argument('--runtime-root', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--pairs', type=int, default=4)
    parser.add_argument('--generations', type=int, default=8)
    args = parser.parse_args()
    if not 1 <= args.pairs <= 32 or not 4 <= args.generations <= 64:
        parser.error('Expected 1..32 pairs and 4..64 generations')
    out = args.output.resolve()
    out.mkdir(parents=True)
    images = {label: dict(path=path, sha256=digest(path))
              for label, path in [('baseline', args.baseline), ('candidate', args.server)]}
    hashes = {label: image['sha256'] for label, image in images.items()}
    result = dict(status='running', images=hashes, pairs=args.pairs, generations=args.generations, cases={})
    with runtime_programs(images, args.runtime_root) as active:
        result['recovery'] = recovery(out / 'recovery', active)
        for case in CASES:
            label = '-'.join(map(str, case))
            record = measure(out / label, case, active, args.pairs, args.generations)
            result['cases'][label] = record
            print(label, record['phases']['hot'], flush=True)
    if any(digest(image['path']) != hashes[name] for name, image in images.items()):
        raise ValueError('Program changed during checks')
    result['status'] = 'passed'
    (out / 'result.json').write_text(json.dumps(result, indent=2) + '\n', encoding='utf8')


if __name__ == '__main__':
    main()
