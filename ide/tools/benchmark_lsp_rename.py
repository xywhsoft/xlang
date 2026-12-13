"""Measure real stdio workspace rename on identical wide projects in ABBA order."""
from __future__ import annotations

import argparse
import hashlib
import json
import math
import os
from pathlib import Path
import statistics
import time

from check_language_snapshots import Client
from check_lsp_analysis_configuration import LISTS, PROFILE
from lsp_profile_inputs import digest, runtime_programs

REPLACEMENT = '新值😀'
ORDER = ('baseline', 'candidate', 'candidate', 'baseline')


def fixture(directory, count, explicit):
    directory.mkdir()
    paths = [directory/'main.xl'] + [directory/f'dep{i:03}.xl' for i in range(1, count)]
    imports = ''.join(f'import "./{p.name}" as {p.stem}\r\n' if explicit else f'import {p.stem}\r\n'
                      for p in paths[1:])
    source = imports + 'func main(...) as int\r\n return dep001.compute()\r\nend\r\n'
    bodies = {p: b'export func compute() as int\r\n return 1\r\nend\r\n' for p in paths[1:]}
    bodies[paths[0]] = source.encode()
    for path, data in bodies.items():
        path.write_bytes(data)
    lists = {k: [] for k in LISTS}
    lists['members'] = [p.as_posix() for p in paths]
    project = dict(schema=1, kind='project', project=(directory/'wide.xlp').as_posix(),
                   configuration='debug', entry=paths[0].as_posix(), directory=directory.as_posix(),
                   analysisProfile=PROFILE, targetKind='exe', packagePath=None, lists=lists)
    catalog = dict(schema=1, selectedProject=project['project'], packagePath=None, projects=[project])
    options = dict(checkOnSave=False, automaticDiagnostics=False, backgroundWorkspaceSymbols=False,
                   diagnosticsBackend='native', automaticWorkspaceDiscovery=False,
                   analysisConfiguration=dict(epoch=1, catalog=catalog))
    return paths, bodies, options


def verify_edit(result, paths):
    expected = {}
    for path, version, line, col in [(paths[0], 7, len(paths), 15), (paths[1], None, 0, 12)]:
        span = dict(start=dict(line=line, character=col), end=dict(line=line, character=col+7))
        expected[path.as_uri()] = dict(textDocument=dict(uri=path.as_uri(), version=version),
                                       edits=[dict(range=span, newText=REPLACEMENT)])
    if set(result) != {'documentChanges'}:
        raise ValueError(f'unexpected workspace edit: {result!r}')
    for doc in result['documentChanges']:
        if doc != expected.pop(doc['textDocument']['uri'], None):
            raise ValueError(f'unexpected edit or document version: {doc!r}')
    if expected:
        raise ValueError(f'missing edits: {list(expected)}')
    return hashlib.sha256(json.dumps(result, sort_keys=True).encode()).hexdigest()


def measure(server, paths, bodies, options, row):
    root = paths[0].parent
    client = Client(server, root/'absent-xl.exe', root)
    try:
        caps = dict(workspace=dict(workspaceEdit=dict(documentChanges=True)))
        client.send('initialize', dict(capabilities=caps, initializationOptions=options), 1)
        reply, _ = client.reply(1)
        row['version'] = reply['result']['serverInfo']['version']
        client.send('initialized', {})
        client.open(paths[0], bodies[paths[0]].decode(), 7)
        params = dict(textDocument=dict(uri=paths[0].as_uri()), position=dict(line=len(paths), character=16),
                      newName=REPLACEMENT)
        for seq in (2, 3, 4):
            start = time.perf_counter_ns()
            client.send('textDocument/rename', params, seq)
            reply, _ = client.reply(seq)
            row['ms'].append((time.perf_counter_ns() - start) / 1e6)
            if 'error' in reply:
                raise ValueError(f'rename rejected: {reply["error"]}')
            h = verify_edit(reply['result'], paths)
            if row.setdefault('editSha256', h) != h:
                raise ValueError('workspace edit changed between requests')
    finally:
        row['stderr'] = client.stop()
        row['exit'] = client.process.returncode
        row['unchanged'] = all(path.read_bytes() == data for path, data in bodies.items())
    if row['exit'] != 0 or row['stderr'] or not row['unchanged']:
        raise ValueError(f'unexpected server exit, stderr or changed source: {row!r}')


def summarize(rows):
    summary = {}
    for group, subset in [('first', slice(1)), ('repeat', slice(1, None)), ('all', slice(None))]:
        stats = {}
        for label in ('baseline', 'candidate'):
            times = sorted(t for row in rows if row['label'] == label for t in row['ms'][subset])
            stats[label] = dict(samples=len(times), p50=statistics.median(times),
                                p95=times[math.ceil(.95 * len(times))-1])
        before, after = stats['baseline']['p50'], stats['candidate']['p50']
        stats['reductionPercent'] = 100 * (before - after) / before
        summary[group] = stats
    return summary


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--baseline', type=Path, required=True)
    parser.add_argument('--candidate', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--files', type=int, default=130)
    parser.add_argument('--cycles', type=int, default=4)
    parser.add_argument('--minimum-reduction-percent', type=float, default=10)
    args = parser.parse_args()
    if not __debug__:
        parser.error('the stdio test client requires Python assertions')
    if not 2 <= args.files <= 1000 or args.cycles < 1 or not 0 <= args.minimum_reduction_percent < 100:
        parser.error('expected 2..1000 files, positive cycles and a reduction in [0, 100)')
    release = (Path(__file__).resolve().parents[2]/'release').resolve(strict=True)
    runtime = release/('win_x64' if os.name == 'nt' else 'linux_x64')
    installed = runtime/('xlang-ls.exe' if os.name == 'nt' else 'xlang-ls')
    output = args.output.resolve()
    if output.is_relative_to(release):
        parser.error('use a fresh output directory outside release')
    images = {k: dict(path=str(p.resolve(strict=True)), sha256=digest(p))
              for k, p in [('baseline', args.baseline), ('candidate', args.candidate)]}
    report = dict(status='failed', programs=images, installedSha256=digest(installed),
                  files=args.files, cycles=args.cycles, minimumReductionPercent=args.minimum_reduction_percent,
                  runs={}, summary={})
    output.mkdir(parents=True, exist_ok=False)
    try:
        with runtime_programs(images, runtime) as active:
            for style in ('module', 'explicit'):
                project = fixture(output/style, args.files, style == 'explicit')
                rows = report['runs'][style] = []
                for label in ORDER * args.cycles:
                    row = dict(label=label, ms=[])
                    rows.append(row)
                    measure(Path(active[label]['path']), *project, row)
                    if row['editSha256'] != rows[0]['editSha256']:
                        raise ValueError('baseline and candidate returned different edits')
                stats = report['summary'][style] = summarize(rows)
                print(style, json.dumps(stats), flush=True)
        if digest(installed) != report['installedSha256'] or any(
                digest(p['path']) != p['sha256'] for p in images.values()):
            raise ValueError('server image changed during measurement')
        passed = all(s['all']['reductionPercent'] >= args.minimum_reduction_percent
                     for s in report['summary'].values())
        report['status'] = 'passed' if passed else 'below-target'
        return 0 if passed else 1
    finally:
        (output/'result.json').write_text(json.dumps(report, indent=2), encoding='utf-8')


if __name__ == '__main__':
    raise SystemExit(main())
