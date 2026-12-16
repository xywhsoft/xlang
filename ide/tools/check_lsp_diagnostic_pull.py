"""Exercise standard document diagnostics through the real native LSP host."""
import argparse
import hashlib
import json
from pathlib import Path
import statistics
import time

from check_language_definitions import position
from check_lsp_automatic_diagnostics import AutomaticClient


GOOD = 'func main(...) as int\n return 7\nend\n'
BAD = 'func main(...) as int\n string text = "😀"; return missingName\nend\n'
DEP = 'export func value() as int\n return 7\nend\n'
DEP_CHANGED = 'export func value(int number) as int\n return number\nend\n'
ENTRY = 'import common\nfunc main(...) as int\n return common.value()\nend\n'


def initialize(client, *, refresh=False, delay=75, pull=True, proof=False):
    capabilities = {'textDocument': {'publishDiagnostics': {'versionSupport': True}}}
    if pull:
        capabilities['textDocument']['diagnostic'] = {}
    if refresh:
        capabilities['workspace'] = {'diagnostics': {'refreshSupport': True}}
    if proof:
        capabilities['experimental'] = {'diagnosticInputProof': True}
    client.send('initialize', {'capabilities': capabilities, 'initializationOptions': {
        'checkOnSave': False, 'diagnosticDelay': delay, 'backgroundWorkspaceSymbols': False,
    }}, 1)
    reply, _ = client.reply(1)
    actual = reply['result']['capabilities'].get('diagnosticProvider')
    assert actual == ({
        'identifier': 'xlang', 'interFileDependencies': True, 'workspaceDiagnostics': True,
    } if pull and not proof else None), reply
    client.send('initialized', {})


def params(path, **fields):
    return {'textDocument': {'uri': path.as_uri()}, **fields}


def pull(client, path, **fields):
    return client.call('textDocument/diagnostic', params(path, **fields))


def wait_refresh(client):
    for _ in range(128):
        message = client.next()
        if message.get('method') == 'workspace/diagnostic/refresh':
            assert 'id' in message and 'params' not in message, message
            client.batch([{'jsonrpc': '2.0', 'id': message['id'], 'result': None}])
            return message
    raise AssertionError('No diagnostic refresh arrived')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--server', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    server, output = args.server.resolve(strict=True), args.output.resolve()
    output.mkdir(parents=True)
    report = {'status': 'failed', 'serverSha256': hashlib.sha256(server.read_bytes()).hexdigest(), 'cases': []}
    clients = []

    def scenario(name, **options):
        root = output / name
        root.mkdir()
        client = AutomaticClient(server, root / 'absent-xl.exe', root)
        clients.append((client, root))
        initialize(client, **options)
        return client, root

    def done(name, **details):
        report['cases'].append({'name': name, **details})

    try:
        c, root = scenario('heap-trim', delay=2000)
        target = root / 'trim.xl'
        valid = 'import memory\nc_size n = memory.trim()\nprintln(n)\n'
        c.open(target, valid)
        report_trim = pull(c, target)
        assert report_trim['items'] == [], report_trim
        c.change(target, valid.replace('trim()', 'trimMissing()'), 2)
        invalid = pull(c, target)
        assert len(invalid['items']) == 1 and invalid['items'][0]['range']['start']['line'] == 1, invalid
        done('memory-trim-resolves-and-unknown-member-is-diagnosed')
        c.stop()

        c, root = scenario('foreground', delay=2000)
        other, active = root / 'unrelated.xl', root / '当前 😀.xl'
        c.open(other, GOOD)
        c.open(active, BAD)
        first = pull(c, active, identifier='xlang')
        assert first['kind'] == 'full' and len(first['items']) == 1, first
        assert first['items'][0]['range']['start'] == position(BAD, BAD.index('missingName')), first
        stats = c.stats()
        assert stats['submittedChecks'] == 1 and stats['dirtyRoots'] == 1, stats
        assert stats['lastAnalysis']['workerThreadId'] != stats['ownerThreadId'], stats
        done('pull-prioritizes-requested-document-and-uses-native-utf16-diagnostics')

        expected = {'kind': 'unchanged', 'resultId': first['resultId']}
        timings = []
        for _ in range(24):
            began = time.perf_counter_ns()
            assert pull(c, active, previousResultId=first['resultId']) == expected
            timings.append((time.perf_counter_ns() - began) / 1e6)
        assert c.stats()['submittedChecks'] == stats['submittedChecks']
        done('warm-unchanged-does-not-run-analysis', rounds=len(timings), medianMs=statistics.median(timings),
             timesMs=timings)
        assert pull(c, active, previousResultId='unknown') == first
        independent = pull(c, other, previousResultId=first['resultId'])
        assert independent['kind'] == 'full' and independent['items'] == [] and independent['resultId'] != first['resultId']
        done('unknown-and-cross-document-result-ids-return-full')
        before = c.quiet()
        idle = c.wait_for(lambda s: s['completedOperations'] >= before['completedOperations'] + 2
                         and not s['observing'])
        assert idle['submittedChecks'] == before['submittedChecks']
        assert pull(c, active, previousResultId=first['resultId']) == expected
        assert pull(c, other, previousResultId=independent['resultId']) == {
            'kind': 'unchanged', 'resultId': independent['resultId'],
        }
        done('unchanged-idle-sweeps-keep-both-pull-result-ids')
        c.change(active, GOOD, 2)
        fixed = pull(c, active, previousResultId=first['resultId'])
        assert fixed['kind'] == 'full' and fixed['items'] == [] and fixed['resultId'] != first['resultId']
        assert pull(c, other, previousResultId=independent['resultId']) == {
            'kind': 'unchanged', 'resultId': independent['resultId'],
        }
        done('overlay-change-clears-current-errors-and-keeps-independent-report-id')
        c.send('textDocument/didClose', params(active))
        c.open(active, BAD)
        reopened = pull(c, active, previousResultId=fixed['resultId'])
        assert reopened['kind'] == 'full' and reopened['resultId'] != fixed['resultId'] and len(reopened['items']) == 1
        done('close-reopen-cannot-reuse-old-document-result')
        for fields in ({'previousResultId': 5}, {'identifier': 'other'}):
            c.request += 1
            c.send('textDocument/diagnostic', params(active, **fields), c.request)
            reply, _ = c.reply(c.request)
            assert reply['error']['code'] == -32602, reply
        c.request += 1
        c.send('textDocument/diagnostic', params(root / 'missing.xl'), c.request)
        reply, _ = c.reply(c.request)
        assert reply['error']['code'] == -32602, reply
        done('invalid-parameters-and-unopened-document-rejected')
        c.stop()
        assert not c.events, c.events

        c, root = scenario('unrequested', delay=0)
        target = root / 'unrequested.xl'
        c.open(target, BAD)
        c.wait_for(lambda counters: counters['completedOperations'] > 0 and not counters['pendingInputs']
                   and not counters['observing'])
        stats = c.stats()
        assert stats['dirtyRoots'] == 1 and stats['submittedChecks'] == 0, stats
        assert pull(c, target)['items']
        assert c.stats()['submittedChecks'] == 1
        done('unrequested-open-document-does-not-spend-analysis-work')
        c.stop()
        assert not c.events, c.events

        c, root = scenario('disk-dependency', refresh=True)
        entry, dep = root / 'main.xl', root / 'common.xl'
        dep.write_text(DEP, encoding='utf8')
        c.open(entry, ENTRY)
        previous = pull(c, entry)
        assert previous['items'] == [], previous
        dep.write_text(DEP_CHANGED, encoding='utf8')
        wait_refresh(c)
        changed = pull(c, entry, previousResultId=previous['resultId'])
        assert changed['kind'] == 'full' and len(changed['items']) == 1, changed
        assert changed['resultId'] != previous['resultId']
        assert pull(c, entry, previousResultId=changed['resultId'])['kind'] == 'unchanged'
        done('disk-dependency-refreshes-with-unchanged-entry-version')
        c.open(dep, DEP_CHANGED)
        c.change(dep, DEP, 2)
        repaired = pull(c, entry, previousResultId=changed['resultId'])
        assert repaired['kind'] == 'full' and repaired['items'] == [], repaired
        assert dep.read_text(encoding='utf8') == DEP_CHANGED
        done('unsaved-dependency-replaces-disk-input')
        c.stop()
        assert not c.events, c.events

        c, root = scenario('cancelled')
        target = root / 'edit.xl'
        source = ''.join(f'func helper_{i}() as int\n return {i}\nend\n' for i in range(512)) + BAD
        uri = target.as_uri()
        c.batch([
            {'jsonrpc': '2.0', 'method': 'textDocument/didOpen', 'params': {
                'textDocument': {'uri': uri, 'languageId': 'xlang', 'version': 1, 'text': source},
            }},
            {'jsonrpc': '2.0', 'method': 'textDocument/diagnostic', 'id': 2, 'params': params(target)},
            {'jsonrpc': '2.0', 'method': '$/cancelRequest', 'params': {'id': 2}},
            {'jsonrpc': '2.0', 'method': 'textDocument/diagnostic', 'id': 3, 'params': params(target)},
            {'jsonrpc': '2.0', 'method': 'textDocument/didChange', 'params': {
                'textDocument': {'uri': uri, 'version': 2}, 'contentChanges': [{'text': GOOD}],
            }},
        ])
        cancelled, _ = c.reply(2)
        superseded, _ = c.reply(3)
        assert cancelled['error']['code'] == -32800 and superseded['error']['code'] == -32801, (cancelled, superseded)
        assert pull(c, target)['items'] == []
        done('cancellation-and-superseded-version-do-not-return-obsolete-reports')
        c.stop()
        assert not c.events, c.events

        c, root = scenario('push-compatibility', proof=True)
        target = root / 'push.xl'
        c.open(target, BAD)
        c.quiet()
        assert len(c.latest[target.as_uri()]['diagnostics']) == 1 and c.latest[target.as_uri()]['xlang']
        c.send('textDocument/diagnostic', params(target), 2)
        rejected, _ = c.reply(2)
        assert rejected['error']['code'] == -32601, rejected
        done('proof-enabled-push-client-keeps-existing-contract')
        report['status'] = 'passed'
        print(f"PASS {len(report['cases'])} standard pull diagnostic scenarios")
    finally:
        for client, root in clients:
            (root / 'stderr.txt').write_text(client.stop(), encoding='utf8')
            (root / 'transcript.json').write_text(json.dumps(client.transcript, ensure_ascii=False, indent=2), encoding='utf8')
        (output / 'result.json').write_text(json.dumps(report, indent=2)+'\n', encoding='utf8')


if __name__ == '__main__':
    main()
