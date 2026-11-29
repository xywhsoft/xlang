"""Run a paced LSP editor lifecycle with a real two-module project."""

import argparse
import json
import os
from pathlib import Path
import sys
import time

from benchmark_lsp_analysis import Counters, distribution, sha
from check_language_definitions import position
from check_lsp_automatic_diagnostics import AutomaticClient
from check_lsp_module_semantics import checked, initialize, source
from lsp_profile_inputs import runtime_programs


ENTRY = ('import member_left\nimport member_right\nfunc main(...) as int\n'
         ' return member_left.compute(3)+member_right.compute(4)\nend\n')
ORIGINAL = 'identity(value)+0'
EDITED = 'identity(value)+11'
INVALID = '"错😀"'
COMMENT = '// 草稿😀'


class LinuxCounters:
    @staticmethod
    def memory(client):
        proc = Path('/proc') / str(client.process.pid)
        status = LinuxCounters.kib_fields(proc / 'status', ('VmRSS', 'VmHWM'))
        pages = LinuxCounters.kib_fields(proc / 'smaps_rollup', ('Private_Clean', 'Private_Dirty'))
        return dict(workingSet=status['VmRSS'], peakWorkingSet=status['VmHWM'],
                    privateResident=pages['Private_Clean'] + pages['Private_Dirty'])

    @staticmethod
    def qualify(rows, minimum, **details):
        available = LinuxCounters.kib_fields(Path('/proc/meminfo'), ('MemAvailable',))['MemAvailable']
        rows.append(dict(time=time.time(), requiredGiB=minimum, availablePhysical=available, **details))
        if available < minimum * 1024**3:
            raise RuntimeError(f'Available Linux memory fell below {minimum:g} GiB: {details}')

    @staticmethod
    def kib_fields(path, names):
        values = {}
        for line in path.read_text(encoding='utf8').splitlines():
            name, _, value = line.partition(':')
            if name in names:
                kib, units = value.split()
                if units != 'kB':
                    raise ValueError(f'Unexpected unit for {name} in {path}: {units}')
                values[name] = int(kib) * 1024
        return values


def close(client, path):
    client.send('textDocument/didClose', dict(textDocument=dict(uri=path.as_uri())))


def replace(client, path, version, text, old, new):
    offset = text.rindex(old)
    span = dict(start=position(text, offset), end=position(text, offset + len(old)))
    client.send('textDocument/didChange', dict(textDocument=dict(uri=path.as_uri(), version=version),
                contentChanges=[dict(range=span, text=new)]))
    return text[:offset] + new + text[offset + len(old):]


def exercise(client, paths, bodies, report, epoch, counters, *, prime_cursor=False):
    entry, left, right = paths
    left_body, right_body = bodies
    checks = []
    samples = []

    def memory(phase):
        counters.qualify(report['resources'], 3.0, epoch=epoch, phase=phase)
        samples.append(dict(phase=phase, **counters.memory(client)))

    def check(label, started, version, *, invalid=False):
        result = checked(client, entry, 1)
        elapsed = (time.perf_counter() - started) * 1000
        diagnostics = result['diagnostics']
        assert result['ok'] is (not invalid) and result['count'] == int(invalid), result
        actual = next(d for d in result['documents'] if Path(d['path']).resolve() == left)
        assert actual['origin'] == ('disk' if version is None else 'overlay'), actual
        assert actual.get('version') == version, actual
        if invalid:
            assert len(diagnostics) == 1 and Path(diagnostics[0]['file']).resolve() == left, diagnostics
        else:
            assert not diagnostics and result['semanticDefinitions'], result
        checks.append(dict(phase=label, wallMs=elapsed, version=version, diagnostics=len(diagnostics),
                           origin=actual['origin'], ir=result['analysis']['lastBuildPersistentIr']))

    def cursor_queries(phase):
        positions = dict(completion=ENTRY.index('member_left.compute') + len('member_left.com'),
                         signatureHelp=ENTRY.index('compute(3)') + len('compute('))
        requests = []
        ids = {}
        for name, offset in positions.items():
            client.request += 1
            ids[client.request] = name
            params = dict(textDocument=dict(uri=entry.as_uri()), version=1, position=position(ENTRY, offset))
            requests.append(dict(jsonrpc='2.0', method=f'textDocument/{name}', params=params, id=client.request))
        pending = set(ids)
        started = time.perf_counter()
        client.batch(requests)
        while pending:
            reply = client.next()
            request = reply.get('id')
            if request not in ids:
                continue
            assert request in pending and 'error' not in reply, reply
            result = reply['result']
            assert result and result['version'] == 1 and result['queryId'] == request, reply
            assert result['analysisContext']['epoch'] == 1, result
            name = ids[request]
            if name == 'completion':
                assert result['available'] and [item['label'] for item in result['items']] == ['compute'], result
                label = 'compute'
            else:
                label = result['signatures'][result['activeSignature']]['label']
                assert label == 'member_left.compute(int value) as int' and result['activeParameter'] == 0, result
            analysis = result.get('analysis', {})
            checks.append(dict(phase=f'{name}-{phase}', wallMs=(time.perf_counter() - started) * 1000,
                               version=1, label=label, queryId=request,
                               semanticWork=analysis.get('lastBuildSemantics'),
                               rawBodyWork=analysis.get('lastBuildRawBodies')))
            pending.remove(request)
        return ids

    started = time.perf_counter()
    client.open(entry, ENTRY)
    client.open(left, left_body)
    client.open(right, right_body)
    check('opened', started, 1)
    memory('opened')

    started = time.perf_counter()
    current = replace(client, left, 2, left_body, ORIGINAL, EDITED)
    check('literal', started, 2)
    comment = COMMENT + '1'
    for version in (3, 4):
        started = time.perf_counter()
        updated = COMMENT + str(version)
        current = replace(client, left, version, current, comment, updated)
        comment = updated
        check('comment', started, version)

    primed = cursor_queries('before-error') if prime_cursor else {}
    started = time.perf_counter()
    event_start = len(client.events)
    current = replace(client, left, 5, current, EDITED, INVALID)
    check('invalid', started, 5, invalid=True)
    cursors = cursor_queries('during-error')
    stats = client.quiet()
    diagnostic = client.latest[left.as_uri()]
    assert stats['enabled'] and diagnostic['version'] == 5 and len(diagnostic['diagnostics']) == 1, diagnostic
    assert diagnostic in client.events[event_start:], client.events[event_start:]

    started = time.perf_counter()
    event_start = len(client.events)
    current = replace(client, left, 6, current, INVALID, EDITED)
    check('repaired', started, 6)
    stats = client.quiet()
    clear = client.latest[left.as_uri()]
    assert not stats['failedRoots'] and clear['version'] == 6 and not clear['diagnostics'], clear
    assert clear in client.events[event_start:], client.events[event_start:]
    expected_cursors = {**primed, **cursors}
    invalidated = {}
    for row in client.transcript:
        message = row.get('receive', {})
        params = message.get('params', {})
        query = params.get('queryId')
        if query not in expected_cursors or 'method' not in message:
            continue
        expected = 'completion' if expected_cursors[query] == 'completion' else 'signature'
        assert message['method'] == f'xlang/{expected}Invalidated' and query not in invalidated, message
        assert params['uri'] == entry.as_uri() and params['version'] == 1 and params['reason'], message
        invalidated[query] = message
    assert invalidated.keys() == expected_cursors.keys(), invalidated
    memory('repaired')

    started = time.perf_counter()
    close(client, left)
    check('closed-to-disk', started, None)
    started = time.perf_counter()
    client.open(left, current)
    check('reopened', started, 1)
    symbol = current.index('compute', current.index('export func '))
    expected = dict(uri=left.as_uri(), range=dict(start=position(current, symbol),
                     end=position(current, symbol + len('compute'))))
    actual = client.call('textDocument/definition', dict(textDocument=dict(uri=entry.as_uri()), version=1,
                         position=position(ENTRY, ENTRY.index('compute(3)') + 1)))
    assert actual == expected, (actual, expected)

    for path in reversed(paths):
        close(client, path)
    stats = client.quiet()
    assert not stats['retainedRoots'] and not stats['publishedFiles'] and not stats['failedRoots'], stats
    memory('closed')
    answers = [row['receive']['id'] for row in client.transcript if row.get('receive', {}).get('id') in expected_cursors]
    assert len(answers) == len(expected_cursors) and set(answers) == expected_cursors.keys(), answers
    return dict(epoch=epoch, checks=checks, memory=samples, closedRoots=stats['retainedRoots'],
                diagnosticOperations=stats['completedOperations'], cursorInvalidations=list(invalidated.values()))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('server', 'runtime-root', 'output'):
        parser.add_argument('--' + name, type=Path, required=True)
    parser.add_argument('--functions-per-module', type=int, default=256)
    parser.add_argument('--epochs', type=int, default=24)
    parser.add_argument('--epoch-period', type=float, default=10,
                        help='Minimum seconds between the starts of consecutive epochs.')
    parser.add_argument('--prime-cursor', action='store_true',
                        help='Query completion and signature help before introducing the dependency error.')
    args = parser.parse_args()
    if sys.platform not in ('win32', 'linux'):
        parser.error('process memory measurements require Windows or Linux procfs')
    if not 1 <= args.functions_per_module <= 512 or not 1 <= args.epochs <= 96 or not 0 <= args.epoch_period <= 30:
        parser.error('require 1..512 functions, 1..96 epochs and a period of 0..30 seconds')
    server = args.server.resolve(strict=True)
    runtime = args.runtime_root.resolve(strict=True)
    output = args.output.resolve()
    if output.is_relative_to(runtime):
        parser.error('write validation evidence outside the release directory')
    folder = output / '项目😀'
    folder.mkdir(parents=True, exist_ok=False)
    entry, left, right = (folder / name for name in ('入口😀.xl', 'member_left.xl', 'member_right.xl'))
    left_body = source(args.functions_per_module, 0, True) + COMMENT + '1\r\n'
    right_body = source(args.functions_per_module, 0, True)
    for path, body in zip((entry, left, right), (ENTRY, left_body, right_body), strict=True):
        path.write_bytes(body.encode('utf8'))
    helpers = ('check_lsp_editor_soak.py', 'check_lsp_module_semantics.py', 'check_lsp_automatic_diagnostics.py',
               'check_lsp_analysis_configuration.py', 'check_language_snapshots.py', 'check_language_definitions.py',
               'benchmark_lsp_analysis.py', 'lsp_profile_inputs.py')
    engine_names = ('xl.exe', 'xl.dll', 'xlc.dll') if os.name == 'nt' else ('xl', 'libxl.so', 'libxlc.so')
    protected = {str(p): sha(p) for p in (server, entry, left, right, *(runtime / name for name in engine_names),
                                        *(Path(__file__).with_name(n) for n in helpers))}
    memory_field = 'private' if os.name == 'nt' else 'privateResident'
    report = dict(status='failed', serverSha256=protected[str(server)], epochs=[], protected=protected, resources=[],
                  settings=dict(functionsPerModule=args.functions_per_module, epochs=args.epochs,
                                secondsBetweenStarts=args.epoch_period, automaticDiagnostics=True,
                                backgroundWorkspaceSymbols=False, primeCursor=args.prime_cursor, sourceLines=sum(body.count('\n')
                                    for body in (ENTRY, left_body, right_body))), platform=sys.platform,
                  memoryField=memory_field)
    counters = Counters() if os.name == 'nt' else LinuxCounters()

    def save():
        (output/'result.json').write_text(json.dumps(report, ensure_ascii=False, indent=2)+'\n', encoding='utf8')

    started = time.monotonic()
    try:
        counters.qualify(report['resources'], 3.0, phase='initial')
        with runtime_programs({'server': dict(path=str(server), sha256=protected[str(server)])},
                              None if server.parent == runtime else runtime) as actual:
            client = AutomaticClient(Path(actual['server']['path']), folder/'no-executor/xl.exe', folder)
            report['pid'] = client.process.pid
            try:
                initialized = initialize(client, entry, [entry, left, right], folder, background_workspace_symbols=False,
                                         automatic_diagnostics=True)
                report['serverInfo'] = initialized['serverInfo']
                for epoch in range(1, args.epochs + 1):
                    tick = time.monotonic()
                    report['epochs'].append(exercise(client, (entry, left, right), (left_body, right_body),
                                                     report, epoch, counters, prime_cursor=args.prime_cursor))
                    save()
                    client.transcript.clear()
                    client.events.clear()
                    client.logs.clear()
                    closed = report['epochs'][-1]['memory'][-1][memory_field]
                    print(f'epoch {epoch}/{args.epochs}, closed {memory_field} bytes {closed}', flush=True)
                    if epoch < args.epochs:
                        time.sleep(max(0, args.epoch_period - (time.monotonic() - tick)))
            finally:
                stderr = client.stop()
                (output/'stderr.log').write_text(stderr, encoding='utf8')
                (output/'last-transcript.json').write_text(json.dumps(client.transcript, ensure_ascii=False), encoding='utf8')
                report['exitCode'] = client.process.returncode
            assert report['exitCode'] == 0 and not stderr, (report['exitCode'], stderr)
        assert all(sha(Path(p)) == digest for p, digest in protected.items())
        report['checkLatencyMs'] = {phase: distribution([check['wallMs'] for epoch in report['epochs']
                                   for check in epoch['checks'] if check['phase'] == phase])
                                   for phase in dict.fromkeys(c['phase'] for c in report['epochs'][0]['checks'])}
        report['status'] = 'passed'
    except BaseException as error:
        report['error'] = repr(error)
        raise
    finally:
        report['elapsedSeconds'] = time.monotonic() - started
        save()
    print('PASS sustained editor lifecycle', len(report['epochs']), 'epochs', flush=True)


if __name__ == '__main__':
    main()
