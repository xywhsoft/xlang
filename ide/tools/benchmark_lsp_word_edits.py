"""Compare cold and single-character completion over stdio using the IDE frame corpus.

The compiler directory supplies the runtime. Each side gets a fresh server and
the same on-disk file. This measures the client round trip, including didOpen
or didChange, separately from rendering and the release analysis matrix.
"""
import argparse
import json
from pathlib import Path
import time

from check_completion_frames import distribution
from check_language_snapshots import Client
from lsp_profile_inputs import digest, runtime_programs


BODY = 'func main(...) as int\n int zzResult = 7\n return zzROther\nend\n'
COMMENT = '// 0123456789abcdef0123456789abcde\n'


def corpus(size, placement):
    helpers = []
    used = len(BODY)
    while len(helpers) < 4096 and used + 160 < size:
        i = len(helpers)
        helper = (f'func frame_helper_{i}(int value) as int\n if value>0 then\n'
                  f' return value+{i}\n end\n return 0\nend\n')
        helpers.append(helper)
        used += len(helper)
    split = dict(start=0, middle=len(helpers)//2, end=len(helpers))[placement]
    before = ''.join(helpers[:split]) + COMMENT * ((size-used)//len(COMMENT))
    return before + BODY + ''.join(helpers[split:]), before.count('\n') + 2, len(helpers)


def measure(client, path, source, line, helpers, version, reference):
    def pos(column):
        return dict(line=line, character=column)

    insert = version % 2 == 0
    document = dict(uri=path.as_uri())
    params = dict(textDocument=document, version=version, position=pos(12 if insert else 11))
    started = time.perf_counter_ns()
    if version == 1:
        client.open(path, source)
    else:
        change = dict(range=dict(start=pos(11), end=pos(11 if insert else 12)), text='e' if insert else '')
        client.send('textDocument/didChange', dict(textDocument=dict(**document, version=version),
                                                   contentChanges=[change]))
    client.send('textDocument/completion', params, 100 + version)
    response, _ = client.reply(100 + version)
    elapsed = (time.perf_counter_ns() - started) / 1e6
    result = response['result']
    analysis = result['analysis']
    word = analysis['lastBuildWordView']
    edits = version - 1
    replacement = dict(start=pos(8), end=pos(17 if insert else 16))
    if not (result['version'] == version and result['prefix'] == ('zzRe' if insert else 'zzR')
            and result['available'] and result['replacementRange'] == replacement
            and [item['label'] for item in result['items']] == ['zzResult']
            and result['items'][0]['textEdit'] == dict(range=replacement, newText='zzResult')):
        raise ValueError(f'Unexpected candidate or stale edit at version {version}')
    if not (analysis['builds'] == analysis['cursorFullParses'] == 1
            and analysis['cursorReusedDeclarations'] == edits * helpers
            and analysis['wordViews'] == analysis['cursorFragmentParses'] == edits
            and word['projected'] == int(edits > 0)
            and (not edits or (word['proofNodes'] > 0 and not word['astMaterialized']))):
        raise ValueError(f'Unexpected completion path at version {version}: {analysis}')
    visible = {k: v for k, v in result.items() if k not in ('durationMs', 'analysis')}
    parity = dict(result=visible, nodes=analysis['wordProofNodes'], parsedBytes=analysis['cursorParsedBytes'])
    if reference.setdefault(version, parity) != parity:
        raise ValueError(f'Completion or logical work differs at version {version}')
    return dict(version=version, ms=elapsed, serviceMs=result['durationMs'])


def summarize(runs, side):
    # The first edit can retire the full parse. Pooling it with later edits
    # hides that cost in long typing sessions. Keep the aggregate for readers
    # comparing these measurements with older reports.
    samples = [test['samples'] for test in runs if test['side'] == side]
    return dict(cold=distribution([rows[0]['ms'] for rows in samples]),
                edit=distribution([r['ms'] for rows in samples for r in rows[1:]]),
                firstEdit=distribution([rows[1]['ms'] for rows in samples]),
                subsequentEdits=distribution([r['ms'] for rows in samples for r in rows[2:]]))


def run(args):
    root = args.output.resolve()
    compiler = args.compiler.resolve(strict=True)
    runtime = compiler.parent
    if root.is_relative_to(runtime):
        raise ValueError('Put measurements outside the runtime directory')
    root.mkdir(parents=True, exist_ok=False)
    path = root / 'main.xl'
    path.write_bytes(BODY.encode())
    source, line, helpers = corpus(args.bytes, args.placement)
    programs = {key: dict(path=str(image.resolve(strict=True)), sha256=digest(image))
                for key, image in [('baseline', args.baseline), ('candidate', args.candidate)]}
    inputs = {str(p): digest(p) for p in (compiler, path, Path(__file__).resolve())}
    report = dict(status='failed', programs=programs, protected=inputs, unit='ms',
                  placement=args.placement, bytes=len(source), helpers=helpers, responses={}, runs=[])
    try:
        with runtime_programs(programs, runtime) as active:
            for pair in range(args.pairs):
                order = ('baseline', 'candidate') if pair % 2 == 0 else ('candidate', 'baseline')
                for side in order:
                    samples = []
                    report['runs'].append(dict(pair=pair, side=side, samples=samples))
                    client = Client(active[side]['path'], compiler, root)
                    try:
                        client.initialize()
                        for version in range(1, args.edits + 2):
                            samples.append(measure(client, path, source, line, helpers, version,
                                                   report['responses']))
                    finally:
                        log = client.stop()
                    if log or client.process.returncode:
                        raise RuntimeError(f'{side} failed to shut down cleanly: {log}')
        if any(digest(p) != h for p, h in inputs.items()):
            raise ValueError('Compiler, file or driver changed during measurement')
        report['summary'] = {side: summarize(report['runs'], side) for side in programs}
        report['status'] = 'passed'
        print(json.dumps(report['summary']))
    finally:
        (root / 'result.json').write_text(json.dumps(report, indent=2) + '\n', encoding='utf8')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for flag in ('baseline', 'candidate', 'compiler', 'output'):
        parser.add_argument('--' + flag, type=Path, required=True)
    parser.add_argument('--bytes', type=int, choices=(8192, 1048576), default=1048576)
    parser.add_argument('--placement', choices=('start', 'middle', 'end'), default='end')
    parser.add_argument('--pairs', type=int, default=4)
    parser.add_argument('--edits', type=int, default=32)
    args = parser.parse_args()
    if not 2 <= args.pairs <= 32 or args.pairs % 2 or not 2 <= args.edits <= 256 or args.edits % 2:
        parser.error('Use 2..32 even pairs and 2..256 even edits per process')
    run(args)
