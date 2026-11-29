"""Validate workspace diagnostics for closed entries, overlays and input changes."""
import argparse
import copy
import hashlib
import json
from pathlib import Path
import time

from check_language_definitions import position
from check_lsp_analysis_configuration import LISTS, PROFILE
from check_lsp_automatic_diagnostics import AutomaticClient
from check_lsp_diagnostic_pull import BAD, GOOD, DEP, ENTRY, pull, wait_refresh


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--server', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    server, output = args.server.resolve(strict=True), args.output.resolve()
    output.mkdir(parents=True)
    report = {'status': 'failed', 'serverSha256': hashlib.sha256(server.read_bytes()).hexdigest(), 'cases': []}
    clients = []

    def client(folder, *, configuration=None, discover=False, pull_enabled=True, refresh=False, background=False):
        c = AutomaticClient(server, folder / 'no-executor/xl.exe', folder)
        clients.append((c, folder))
        params = {
            'capabilities': {'textDocument': {'diagnostic': {}}} if pull_enabled else {},
            'initializationOptions': {'checkOnSave': False, 'backgroundWorkspaceSymbols': background},
        }
        if configuration is not None:
            params['initializationOptions']['analysisConfiguration'] = configuration
        if refresh:
            params['capabilities']['workspace'] = {'diagnostics': {'refreshSupport': True}}
        if discover:
            params['workspaceFolders'] = [{'uri': folder.as_uri(), 'name': folder.name}]
        c.send('initialize', params, 1)
        answer, _ = c.reply(1)
        options = answer['result']['capabilities'].get('diagnosticProvider', {})
        assert bool(options.get('workspaceDiagnostics', False)) == pull_enabled, answer
        c.send('initialized', {})
        return c

    def request(c, previous=()):
        result = c.call('workspace/diagnostic', {'identifier': 'xlang', 'previousResultIds': list(previous)})
        rows = result['items']
        assert len(rows) == len({r['uri'] for r in rows}), rows
        return {r['uri']: r for r in rows}

    def previous(rows):
        return [{'uri': uri, 'value': row['resultId']} for uri, row in rows.items() if 'resultId' in row]

    def stats(c):
        return c.call('xlang/workspaceDiagnosticStats')

    def member(folder, name, body):
        path = folder / name
        path.write_bytes(body.encode('utf8'))
        return path

    def error(c, fields, code):
        c.request += 1
        c.send('workspace/diagnostic', fields, c.request)
        reply, _ = c.reply(c.request)
        assert reply.get('error', {}).get('code') == code, reply

    def done(name, **data):
        report['cases'].append({'name': name, **data})

    try:
        folder = output / 'configured'
        folder.mkdir()
        entry = member(folder, 'main.xl', ENTRY)
        dep = member(folder, 'common.xl', DEP)
        orphan = member(folder, '独立 😀.xl', BAD)
        lists = {name: [] for name in LISTS}
        lists['members'] = [p.as_posix() for p in (entry, dep, orphan)]
        project = dict(schema=1, kind='project', project=(folder/'A.xlp').as_posix(), configuration='Debug',
                       entry=entry.as_posix(), directory=folder.as_posix(), analysisProfile=PROFILE,
                       targetKind='exe', packagePath=None, lists=lists)

        def config(epoch, *projects):
            return dict(epoch=epoch, catalog=dict(schema=1, projects=list(projects), selectedProject='', packagePath=None))

        c = client(folder, configuration=config(1, project))
        first = request(c)
        assert set(first) == {p.as_uri() for p in (entry, dep, orphan)}, first
        assert all(row['kind'] == 'full' and row['version'] is None and row['resultId'] for row in first.values())
        assert first[entry.as_uri()]['items'] == first[dep.as_uri()]['items'] == []
        assert len(first[orphan.as_uri()]['items']) == 1
        assert first[orphan.as_uri()]['items'][0]['range']['start'] == position(BAD, BAD.index('missingName'))
        cold = stats(c)
        assert cold['roots'] == 3 and cold['captured'] == 2 and cold['covered'] == 1, cold
        assert cold['coordinatorThread'] != c.stats()['ownerThreadId'], cold
        done('closed-project-imports-and-orphan-error-with-native-utf16-coordinates', cold=cold)

        started = time.perf_counter_ns()
        warm = request(c, previous(first))
        warm_ms = (time.perf_counter_ns() - started) / 1e6
        assert all(row['kind'] == 'unchanged' and 'items' not in row for row in warm.values()), warm
        proof = stats(c)
        assert proof['captured'] == 0 and proof['reused'] == 2, proof
        done('unchanged-reports-reuse-validated-per-entry-cache', warm=proof, elapsedMs=warm_ms)

        c.open(orphan, GOOD, version=7)
        repaired = request(c, previous(first))
        assert repaired[orphan.as_uri()]['version'] == 7 and repaired[orphan.as_uri()]['items'] == [], repaired
        assert repaired[entry.as_uri()]['kind'] == repaired[dep.as_uri()]['kind'] == 'unchanged'
        assert pull(c, orphan)['items'] == []
        assert orphan.read_bytes() == BAD.encode()
        c.change(orphan, GOOD, 8)
        current = request(c, previous(repaired))
        assert current[orphan.as_uri()]['version'] == 8 and current[orphan.as_uri()]['kind'] == 'unchanged', current
        c.send('textDocument/didClose', {'textDocument': {'uri': orphan.as_uri()}})
        disk = request(c, previous(current))
        assert len(disk[orphan.as_uri()]['items']) == 1 and disk[orphan.as_uri()]['version'] is None
        done('unsaved-and-identical-version-updates-use-current-wire-versions')

        broken_dep = 'export func value() as int\n return missingName\nend\n'
        dep.write_bytes(broken_dep.encode())
        changed = request(c, previous(disk))
        assert len(changed[dep.as_uri()]['items']) == 1 and changed[dep.as_uri()]['version'] is None, changed
        assert changed[orphan.as_uri()]['kind'] == 'unchanged'
        dep.write_bytes(DEP.encode())
        fixed = request(c, previous(changed))
        assert fixed[dep.as_uri()]['items'] == []
        done('disk-dependency-invalidates-cached-report-without-watcher-message')

        second = copy.deepcopy(project)
        second.update(project=(folder/'B.xlp').as_posix(), configuration='Release')
        c.call('xlang/configureAnalysis', config(2, project, second))
        both = request(c)
        assert len(both) == 3 and len(both[orphan.as_uri()]['items']) == 1, both
        c.call('xlang/configureAnalysis', config(3))
        gone = request(c, previous(both))
        assert all(row == {'uri': uri, 'version': None, 'kind': 'full', 'items': []} for uri, row in gone.items())
        assert set(gone) == set(both) and request(c) == {}
        done('multiple-owners-deduplicate-and-scope-removal-withdraws-reports')
        error(c, {}, -32602)
        error(c, {'previousResultIds': [], 'identifier': 'another'}, -32602)
        error(c, {'previousResultIds': [dict(uri=entry.as_uri(), value=3)]}, -32602)
        error(c, {'previousResultIds': [dict(uri='not-a-file-uri', value='id')]}, -32602)
        error(c, {'previousResultIds': previous(both) * 2}, -32602)
        done('invalid-identifiers-and-previous-reports-fail-closed')
        c.stop()
        assert not c.events, c.events

        c = client(folder, configuration=config(1, project), background=True)
        previous_scope = request(c)
        assert stats(c)['captured'] == 2
        c.call('xlang/configureAnalysis', config(2))
        deadline = time.monotonic() + 5
        while True:
            idle = c.call('xlang/workspaceSymbolStats')['background']
            assert not idle['failed'], idle
            if idle['epoch'] == 2 and idle['completed'] > 0 and not idle['running'] and not idle['pending']:
                break
            assert time.monotonic() < deadline, idle
            time.sleep(.01)
        assert not idle['index.rows'], idle
        c.call('xlang/configureAnalysis', config(3, project))
        resumed = request(c, previous(previous_scope))
        assert set(resumed) == set(previous_scope) and all(row['kind'] == 'unchanged' for row in resumed.values()), resumed
        rebuilt = stats(c)
        assert rebuilt['captured'] == 2 and rebuilt['reused'] == 0, rebuilt
        assert request(c) == previous_scope and stats(c)['reused'] == 2
        done('idle-scope-retirement-releases-workspace-diagnostic-proofs', rebuilt=rebuilt)
        c.stop()

        folder = output / 'discovery'
        folder.mkdir()
        disk_source = member(folder, 'closed.xl', BAD)
        c = client(folder, discover=True, refresh=True)
        rows = request(c)
        assert set(rows) == {disk_source.as_uri()} and len(rows[disk_source.as_uri()]['items']) == 1, rows
        done('immediately-pulled-auto-discovered-workspace-includes-closed-sources')
        disk_source.write_bytes(GOOD.encode())
        c.send('workspace/didChangeWatchedFiles', {'changes': [{'uri': disk_source.as_uri(), 'type': 2}]})
        wait_refresh(c)
        fixed = request(c, previous(rows))
        assert fixed[disk_source.as_uri()]['items'] == [] and fixed[disk_source.as_uri()]['version'] is None, fixed
        done('watched-closed-file-change-requests-workspace-refresh')
        c.stop()

        folder = output / 'cancel'
        folder.mkdir()
        target = folder / 'capture.xl'
        source = ''.join(f'func helper_{i}() as int\n return {i}\nend\n' for i in range(1024)) + BAD
        c = client(folder)
        c.batch([
            {'jsonrpc': '2.0', 'method': 'textDocument/didOpen', 'params': {
                'textDocument': {'uri': target.as_uri(), 'languageId': 'xlang', 'version': 1, 'text': source}}},
            {'jsonrpc': '2.0', 'method': 'workspace/diagnostic', 'id': 2, 'params': {'previousResultIds': []}},
            {'jsonrpc': '2.0', 'method': '$/cancelRequest', 'params': {'id': 2}},
            {'jsonrpc': '2.0', 'method': 'workspace/diagnostic', 'id': 3, 'params': {'previousResultIds': []}},
            {'jsonrpc': '2.0', 'method': 'textDocument/didChange', 'params': {
                'textDocument': {'uri': target.as_uri(), 'version': 2}, 'contentChanges': [{'text': GOOD}]}},
        ])
        cancelled, _ = c.reply(2)
        superseded, _ = c.reply(3)
        assert cancelled['error']['code'] == -32800 and superseded['error']['code'] == -32801, (cancelled, superseded)
        final = request(c)
        assert final[target.as_uri()]['version'] == 2 and final[target.as_uri()]['items'] == []
        done('cancellation-and-input-change-fence-then-foreground-recovery')
        c.stop()

        folder = output / 'concurrent'
        folder.mkdir()
        main_text = 'func main(...) as int\n int result = 7\n return res\nend\n'
        main = member(folder, 'main.xl', GOOD)
        body = ''.join(f'func helper_{i}() as int\n return {i}\nend\n' for i in range(512))
        files = [member(folder, f'closed_{i}.xl', body) for i in range(16)]
        large = copy.deepcopy(project)
        large.update(project=(folder/'large.xlp').as_posix(), entry=main.as_posix(), directory=folder.as_posix())
        large['lists']['members'] = [path.as_posix() for path in [main, *files]]
        c = client(folder, configuration=config(1, large))
        c.open(main, main_text)
        pos = position(main_text, main_text.rindex('res')+3)
        began = time.perf_counter_ns()
        c.batch([
            {'jsonrpc': '2.0', 'method': 'workspace/diagnostic', 'id': 2, 'params': {'previousResultIds': []}},
            {'jsonrpc': '2.0', 'method': 'textDocument/completion', 'id': 3,
             'params': {'textDocument': {'uri': main.as_uri()}, 'position': pos}},
        ])
        replies = {}
        order = []
        times = {}
        while len(replies) < 2:
            reply = c.next()
            if reply.get('id') in (2, 3):
                replies[reply['id']] = reply
                order.append(reply['id'])
                times[reply['id']] = (time.perf_counter_ns()-began)/1e6
        assert order == [3, 2], (order, times)
        assert [item['label'] for item in replies[3]['result']['items']] == ['result']
        assert len(replies[2]['result']['items']) == 17, replies[2]
        done('foreground-completion-returns-while-closed-workspace-is-checked',
             sourceLines=sum(path.read_bytes().count(b'\n') for path in files),
             completionMs=times[3], workspaceMs=times[2])
        initial = {row['uri']: row for row in replies[2]['result']['items']}
        warm = request(c, previous(initial))
        assert set(warm) == set(initial) and all(row['kind'] == 'unchanged' for row in warm.values()), warm
        assert stats(c)['reused'] == 17
        edited = files[-1]
        changed = body + BAD
        edited.write_bytes(changed.encode('utf8'))
        c.send('workspace/didChangeWatchedFiles', {'changes': [{'uri': edited.as_uri(), 'type': 2}]})
        rebuilt = request(c, previous(warm))
        diagnostics = rebuilt[edited.as_uri()]['items']
        assert len(diagnostics) == 1 and diagnostics[0]['range']['start'] == position(changed, changed.index('missingName'))
        assert all(row['kind'] == 'unchanged' for uri, row in rebuilt.items() if uri != edited.as_uri()), rebuilt
        reuse = stats(c)
        assert reuse['captured'] == 1 and reuse['reused'] == 16, reuse
        done('large-workspace-diagnostics-recheck-only-the-edited-closed-member', reuse=reuse)
        c.stop()

        folder = output / 'push'
        folder.mkdir()
        c = client(folder, pull_enabled=False)
        error(c, {'previousResultIds': []}, -32601)
        done('pull-requires-negotiated-native-diagnostic-provider')
        report['status'] = 'passed'
        print(f"PASS {len(report['cases'])} workspace diagnostic scenarios")
    finally:
        for c, folder in clients:
            (folder/'stderr.txt').write_text(c.stop(), encoding='utf8')
            (folder/'transcript.json').write_text(json.dumps(c.transcript, ensure_ascii=False, indent=2), encoding='utf8')
        (output/'result.json').write_text(json.dumps(report, indent=2)+'\n', encoding='utf8')


if __name__ == '__main__':
    main()
