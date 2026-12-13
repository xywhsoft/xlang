"""Compare editing an overloaded subscript with 0.156, checking each protocol response."""
import argparse
import json
from pathlib import Path

from benchmark_lsp_property_edits import AutomaticClient, distribution, measure
from lsp_profile_inputs import digest, runtime_programs


def compare(args):
    runtime = args.compiler.resolve(strict=True).parent
    out = args.output.resolve()
    if out.is_relative_to(runtime):
        raise ValueError('Put measurements outside the runtime directory')
    out.mkdir(parents=True)
    entry = out / 'main.xl'
    entry.write_bytes(b'// unsaved document\n')
    programs = {name: dict(path=str(path.resolve(strict=True)), sha256=digest(path))
                for name, path in [('baseline', args.baseline), ('candidate', args.candidate)]}
    here = Path(__file__).resolve()
    inputs = {str(p): digest(p) for p in (args.compiler.resolve(), entry, here,
              here.with_name('benchmark_lsp_property_edits.py'), here.with_name('benchmark_lsp_word_edits.py'))}
    report = dict(status='failed', programs=programs, inputs=inputs, pairs=args.pairs, edits=34, runs=[])
    try:
        with runtime_programs(programs, runtime) as active:
            for pair in range(args.pairs):
                for side in (tuple(programs) if pair % 2 == 0 else tuple(reversed(programs))):
                    client = AutomaticClient(Path(active[side]['path']), out/'absent-xl', out)
                    try:
                        run = measure(client, entry, 8192, 'argument', 34, indexed=True,
                                      expect_recheck=side == 'baseline')
                        report['runs'].append(dict(run, side=side, pair=pair))
                    finally:
                        error = client.stop()
                        if client.process.returncode or error:
                            raise RuntimeError((side, client.process.returncode, error[:300]))
        if any(digest(p) != h for p, h in inputs.items()):
            raise ValueError('Changed input')
        summary = {}
        for side in programs:
            rows = [r['samplesMs'] for r in report['runs'] if r['side'] == side]
            summary[side] = dict(coldMs=distribution([row[0] for row in rows]),
                                 firstEditMs=distribution([row[1] for row in rows]),
                                 subsequentMs=distribution([t for row in rows for t in row[2:]]))
        report['summary'] = summary
        report['status'] = 'passed'
        print(json.dumps(summary))
    finally:
        (out/'result.json').write_text(json.dumps(report, indent=2)+'\n', encoding='utf8')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ('baseline', 'candidate', 'compiler', 'output'):
        parser.add_argument('--'+key, type=Path, required=True)
    parser.add_argument('--pairs', type=int, choices=range(2, 33, 2), default=6)
    compare(parser.parse_args())
