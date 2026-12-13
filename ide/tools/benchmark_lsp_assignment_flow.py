"""Compare assignment flow and completion over stdio on identical unsaved documents."""
import argparse
import hashlib
import json
from pathlib import Path
import time

from benchmark_lsp_word_edits import BODY, corpus, distribution
from check_lsp_empty_argument import AutomaticClient, CompletionDocument
from lsp_profile_inputs import digest, runtime_programs


BRANCH = ('func main(...) as int\n int zzBranch\n if true then\n  zzBranch=1\n'
          ' else\n  zzBranch=2\n end\n return zzBranch\nend\n')
GAP = 'func main(...) as int\n const int zzConst=7\n int zzEmpty\n int zzResult=7\n '
AFTER = '\n return zzResult\nend\n'
UNASSIGNED = 'local variable is read before it is definitely assigned'


def comparable(result):
    """Keep the entire response including logical work, apart from clock and thread IDs."""
    body = dict(result)
    del body['durationMs']
    analysis = body['analysis'] = dict(body['analysis'])
    for name in ('workerThreadId', 'captureThreadId', 'adapterThreadId'):
        del analysis[name]
    data = json.dumps(body, ensure_ascii=False, sort_keys=True, separators=(',', ':')).encode()
    return hashlib.sha256(data).hexdigest()


def exercise(client, path, head, tail, mode, helpers, responses):
    samples = {}

    def measure(label, action):
        start = time.perf_counter_ns()
        result = action()
        ms = (time.perf_counter_ns()-start) / 1e6
        key = mode + '/' + label
        signature = comparable(result)
        if responses.setdefault(key, signature) != signature:
            raise ValueError('Result or work differs for ' + key)
        samples[key] = dict(ms=ms, serviceMs=result['durationMs'])
        return result

    if mode == 'check':
        doc = CompletionDocument(client, path, True, head + BRANCH + tail)

        def check(phase, messages):
            query = dict(textDocument=doc.doc, version=doc.version)
            result = measure(phase, lambda: client.call('xlang/check', query))
            if (result['version'] != doc.version or result['ok'] != (not messages)
                    or [item['message'] for item in result['diagnostics']] != messages):
                raise ValueError((phase, result['diagnostics'][:3]))

        check('cold', [])
        target = 'zzBranch=2'
        at = doc.source.index(target)
        doc.edit(at, at+len(target), '')
        check('missing-branch', [UNASSIGNED])
        doc.edit(at, at, target)
        check('restore-branch', [])
        doc.change(head + 'int zzGlobal = 5\n' + BRANCH.replace('zzBranch=2', 'zzBranch=zzGlobal') + tail)
        check('global-read', [])
        doc.change(head + BRANCH.replace(target, 'frame_helper_0=7') + tail)
        check('write-function', ['函数名不能作为赋值目标', UNASSIGNED])
        return samples

    if mode == 'statement':
        doc = CompletionDocument(client, path, True, head + GAP + AFTER + tail)
        at = len(head) + len(GAP)
        first = measure('cold', lambda: doc.complete(at))
        if (not first['available'] or not any(row['label'] == 'zzResult' for row in first['items'])
                or first['isIncomplete'] != (helpers >= 4096)
                or (first['isIncomplete'] and len(first['items']) != 4096)):
            raise ValueError('Expected in-scope locals and bounded completion')

        def type_prefix():
            doc.edit(at, at, 'zz')
            return doc.complete(at+2)

        narrowed = measure('prefix', type_prefix)
        if (narrowed['isIncomplete'] or sorted(i['label'] for i in narrowed['items']) != ['zzConst', 'zzResult']
                or narrowed['analysis']['cursorReusedDeclarations'] != helpers):
            raise ValueError('Stale or incomplete prefix response')
        return samples

    doc = CompletionDocument(client, path, True, head + BODY + tail)
    at = doc.source.index('zzROther') + 3
    result = measure('cold', lambda: doc.complete(at))
    if result['prefix'] != 'zzR' or [r['label'] for r in result['items']] != ['zzResult']:
        raise ValueError('Expected local variable at expression cursor')
    return samples


def run(args):
    compiler = args.compiler.resolve(strict=True)
    out = args.output.resolve()
    if out.is_relative_to(compiler.parent):
        raise ValueError('Put benchmark logs outside the runtime')
    source, _, helpers = corpus(args.bytes, 'middle')
    head, tail = source.split(BODY)
    programs = {k: dict(path=str(p.resolve(strict=True)), sha256=digest(p))
                for k, p in [('baseline', args.baseline), ('candidate', args.candidate)]}
    out.mkdir(parents=True, exist_ok=False)
    path = out / 'main.xl'
    path.write_bytes(b'// overlay only\n')
    protected = {str(p): digest(p) for p in (path, compiler, Path(__file__).resolve())}
    runs, responses, summary = [], {}, {}
    report = dict(status='failed', programs=programs, helpers=helpers, protected=protected,
                  targetBytes=args.bytes, unit='ms', runs=runs, responses=responses, summary=summary)
    try:
        with runtime_programs(programs, compiler.parent) as active:
            for mode in ('statement', 'expression', 'check'):
                for pair in range(args.pairs):
                    order = ('baseline', 'candidate') if pair % 2 == 0 else ('candidate', 'baseline')
                    for side in order:
                        client = AutomaticClient(Path(active[side]['path']), out/'absent-xl.exe', out)
                        try:
                            samples = exercise(client, path, head, tail, mode, helpers, responses)
                            runs.append(dict(mode=mode, pair=pair, side=side, samples=samples))
                        finally:
                            stderr = client.stop()
                            if stderr or client.process.returncode:
                                raise RuntimeError((side, client.process.returncode, stderr[:200]))
        if any(digest(name) != value for name, value in protected.items()):
            raise ValueError('Inputs changed during measurement')
        for key in responses:
            stats = summary[key] = {}
            for side in programs:
                values = [r['samples'][key]['ms'] for r in runs if r['side'] == side and key in r['samples']]
                if len(values) != args.pairs:
                    raise ValueError('Missing measurement for ' + key)
                stats[side] = distribution(values)
            stats['medianReductionPercent'] = round(100*(1-stats['candidate']['p50']/stats['baseline']['p50']), 2)
        report['status'] = 'passed'
        print(json.dumps(summary))
    finally:
        (out/'result.json').write_text(json.dumps(report, indent=2)+'\n', encoding='utf8')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for option in ('baseline', 'candidate', 'compiler', 'output'):
        parser.add_argument('--'+option, type=Path, required=True)
    parser.add_argument('--bytes', type=int, choices=(8192, 1048576), default=1048576)
    parser.add_argument('--pairs', type=int, default=4)
    args = parser.parse_args()
    if args.pairs not in range(2, 33, 2):
        parser.error('Use 2..32 even pairs')
    run(args)
