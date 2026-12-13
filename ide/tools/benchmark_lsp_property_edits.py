"""Time unsaved property prefix edits and verify getter/setter selection after each change."""
import argparse
import json
from pathlib import Path
import time

from benchmark_lsp_word_edits import BODY, corpus, distribution
from check_lsp_empty_argument import AutomaticClient, CompletionDocument, location, position
from lsp_profile_inputs import digest, runtime_programs


BOX = """class Score
 get zzValue() as int
  return 1
 end
 let zzValue(int value)
 end
 get zzView() as int
  return 2
 end
 let zzVisit(int value)
 end
end
func main(...) as int
 auto score=Score()
 """
MODES = {'read': 'return score.zzVOld', 'write': 'score.zzVOld = 7\n return 0',
         'compound': 'score.zzVOld += 1\n return 0'}
GRID = """class Grid
 get zzValue(int i) as int
  return i
 end
 get zzValue(string key) as string
  return key
 end
 let zzValue(int i,int value)
 end
 get zzView(int i) as int
  return i+1
 end
 let zzVisit(int i,int value)
 end
end
func main(...) as int
 auto g=Grid()
 int zzVariant=1
 int zzVisible=2
 """
INDEXED = {'read': 'return g.zzVOld[1]', 'write': 'g.zzVOld[1] = 7\n return 0',
           'compound': 'g.zzVOld[1] += 1\n return 0', 'argument': 'return g.zzValue[zzVOld]'}


def measure(client, path, size, mode, edits, indexed=False, *, expect_recheck=False):
    base, _, helpers = corpus(size, 'middle')
    body = GRID + INDEXED[mode] if indexed else BOX + MODES[mode]
    source = base.replace(BODY, body + '\nend\n')
    start = source.index('zzVOld')
    origin = position(source, start)

    def pos(relative):
        return dict(line=origin['line'], character=origin['character'] + relative)

    def span(left, right):
        return dict(start=pos(left), end=pos(right))

    doc = CompletionDocument(client, path, True, source, kinds=[2, 3, 5, 6, 7, 10, 21])
    if mode == 'argument':
        accessor, kind, labels = 'int ', 6, ['zzVariant', 'zzVisible']
    else:
        accessor, kind, labels = 'get ' if mode == 'read' else 'let ', 10, ['zzValue']
        if mode != 'compound':
            labels.append('zzView' if mode == 'read' else 'zzVisit')
    decl = {label: location(path, source, label, source.index(accessor + label) + 4) for label in labels}
    times = []
    for step in range(edits+1):
        insert = step % 2
        version = step+1
        change = dict(range=span(3, 3 if insert else 4), text='a' if insert else '')
        params = dict(textDocument=doc.doc, version=version, position=pos(3+insert))
        begin = time.perf_counter_ns()
        if step:
            client.send('textDocument/didChange', dict(textDocument={**doc.doc, 'version': version},
                                                       contentChanges=[change]))
        result = client.call('textDocument/completion', params)
        times.append((time.perf_counter_ns()-begin)/1e6)
        expected = labels[:1] if insert else labels
        items = result['items']
        if not (result['version'] == version and result['available'] and not result['isIncomplete']
                and result['prefix'] == ('zzVa' if insert else 'zzV')
                and result['replacementRange'] == result['itemDefaults']['editRange'] == span(0, 6+insert)
                and sorted(item['label'] for item in items) == sorted(expected)
                and all(x['kind'] == kind and x['detail'] == 'int' and 'textEdit' not in x
                        and x['data']['declaration'] == decl[x['label']] for x in items)):
            raise ValueError((mode, size, version, items[:3]))
    work = result['analysis']
    # A 0.156 reference rechecks this scope once per edit. Require the
    # exact expected route on both sides of a comparison.
    expected_views = 0 if expect_recheck else edits
    if not (work['cursorFullParses'] == 1 and work['builds'] == 1+edits-expected_views
            and work['cursorFragmentParses'] == edits and work['wordViews'] == expected_views
            and work['cursorReusedDeclarations'] == (helpers+1)*edits):
        raise ValueError(f'Unexpected incremental work after {mode} edits: {work}')
    return dict(bytes=len(source.encode()), helpers=helpers, mode=mode, coldMs=times[0],
                firstEditMs=times[1], subsequentMs=distribution(times[2:]), samplesMs=times,
                work={k: work[k] for k in ('builds', 'cursorFullParses', 'cursorFragmentParses',
                                            'wordViews', 'cursorReusedDeclarations')})


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    for key in ('server', 'compiler', 'output'):
        ap.add_argument('--' + key, required=True, type=Path)
    ap.add_argument('--edits', type=int, default=34)
    ap.add_argument('--indexed', action='store_true', help='Use overloaded indexed accessors and edit their arguments')
    args = ap.parse_args()
    if not 4 <= args.edits <= 256:
        ap.error('Choose 4..256 edits')
    runtime = args.compiler.resolve(strict=True).parent
    out = args.output.resolve()
    if out.is_relative_to(runtime):
        ap.error('Select an output directory outside the runtime')
    out.mkdir(parents=True)
    path = out/'main.xl'
    path.write_bytes(b'// unsaved document\n')
    protected = {str(x.resolve()): digest(x) for x in (args.server, args.compiler, path, Path(__file__))}
    report = dict(status='failed', inputs=protected, edits=args.edits, indexed=args.indexed, runs=[])
    try:
        program = dict(path=args.server.resolve(), sha256=digest(args.server))
        with runtime_programs({'server': program}, runtime) as active:
            for size in (8192, 1048576):
                for mode in (INDEXED if args.indexed else MODES):
                    client = AutomaticClient(Path(active['server']['path']), out/'absent-xl', out)
                    try:
                        record = measure(client, path, size, mode, args.edits, args.indexed)
                        report['runs'].append(record)
                        print(size, mode, record['subsequentMs'], record['work'], flush=True)
                    finally:
                        error = client.stop()
                        if client.process.returncode or error:
                            raise RuntimeError((client.process.returncode, error[:300]))
        if any(digest(p) != value for p, value in protected.items()):
            raise ValueError('Inputs changed')
        report['status'] = 'passed'
    finally:
        (out/'result.json').write_text(json.dumps(report, indent=2)+'\n', encoding='utf8')


if __name__ == '__main__':
    main()
