"""Verify explicit checks can use an identical native analysis already in flight."""

import argparse
from collections import Counter
import json
from pathlib import Path
from time import perf_counter

from check_language_definitions import position
from check_lsp_analysis_configuration import LISTS, PROFILE
from check_lsp_automatic_diagnostics import AutomaticClient
from check_lsp_module_semantics import source
from lsp_profile_inputs import digest


GOOD = 'func main(...) as int\n return 7\nend\n'
BODY = source(192, 0, True) + 'func main(...) as int\r\n int answer=compute(3)\r\n return answer\r\nend\r\n'
ERROR = BODY.replace('return answer', 'return missingName')


def request(method, params, id=None):
    message = dict(jsonrpc='2.0', method=method, params=params)
    if id is not None:
        message['id'] = id
    return message


def params(path, **fields):
    return dict(textDocument=dict(uri=path.as_uri()), **fields)


def replies(client, *ids):
    pending, result = set(ids), {}
    while pending:
        message = client.next()
        id = message.get('id')
        if id in ids:
            assert id in pending, message
            pending.remove(id)
            result[id] = message
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--server', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    server = args.server.resolve(strict=True)
    output = args.output.resolve()
    output.mkdir(parents=True, exist_ok=False)
    report = dict(status='failed', serverSha256=digest(server), cases=[])
    clients = []

    def scenario(name, *, automatic=True, project=False):
        folder = output / name
        folder.mkdir()
        entry, member = folder / 'main.xl', folder / 'member.xl'
        caps = dict(textDocument=dict(publishDiagnostics=dict(versionSupport=True)))
        options = dict(automaticDiagnostics=automatic, checkOnSave=False, diagnosticDelay=0,
                       backgroundWorkspaceSymbols=False)
        if project:
            project_file = (folder / 'project.xlp').as_posix()
            lists = {key: [] for key in LISTS}
            lists['members'] = [entry.as_posix(), member.as_posix()]
            context = dict(schema=1, kind='project', project=project_file, configuration='debug',
                           entry=entry.as_posix(), directory=folder.as_posix(), analysisProfile=PROFILE,
                           targetKind='exe', packagePath='', lists=lists)
            options['analysisConfiguration'] = dict(epoch=1, catalog=dict(
                schema=1, projects=[context], selectedProject=project_file, packagePath=''))
            caps['textDocument']['diagnostic'] = {}
        client = AutomaticClient(server, folder / 'no-compiler/xl', folder)
        clients.append((client, folder))
        client.send('initialize', dict(capabilities=caps, initializationOptions=options), 1)
        initialized, _ = client.reply(1)
        report['version'] = initialized['result']['serverInfo']['version']
        client.send('initialized', {})
        return client, entry, member

    def active(client):
        stats = client.wait_for(lambda s: s['checking'], timeout=8)
        assert stats['submittedChecks'] == 1, stats

    def done(name, client, **details):
        client.stop()
        assert client.process.returncode == 0, client.stderr
        requests = Counter(frame['send']['id'] for frame in client.transcript if 'id' in frame.get('send', {}))
        responses = Counter(frame['receive']['id'] for frame in client.transcript if 'id' in frame.get('receive', {}))
        assert requests == responses, (requests, responses)
        report['cases'].append(dict(name=name, **details))

    try:
        c, entry, _ = scenario('shared-background')
        c.open(entry, BODY)
        active(c)
        t = perf_counter()
        c.batch([request('xlang/check', params(entry, version=1), 'explicit'),
                 request('xlang/check', params(entry, version=1), 'second'),
                 request('xlang/checkSaved', params(entry, version=1), 'saved')])
        rows = replies(c, 'explicit', 'second', 'saved')
        assert 'result' in rows['explicit'], rows['explicit']
        result = rows['explicit']['result']
        ms = (perf_counter() - t) * 1000
        assert result['ok'] and result['checkId'] == 'explicit' and result['semanticDefinitions'], result
        assert result['analysis']['builds'] == 1 and result['analysis']['cacheHits'] == 0, result['analysis']
        assert rows['second']['error']['code'] == rows['saved']['error']['code'] == -32001, rows
        definition = c.call('textDocument/definition', params(entry, checkId='explicit', version=1,
            position=position(BODY, BODY.rindex('answer'))))
        assert definition['uri'] == entry.as_uri() and definition['range']['start'] == position(BODY, BODY.index('answer')), definition
        stats = c.quiet()
        assert stats['submittedChecks'] == 1 and c.latest[entry.as_uri()]['version'] == 1, stats
        done('explicit-reuses-one-background-check-and-keeps-binding', c, milliseconds=ms)

        c, entry, _ = scenario('cancel-explicit')
        c.open(entry, ERROR)
        active(c)
        c.batch([request('xlang/check', params(entry, version=1), 27),
                 request('$/cancelRequest', dict(id=27))])
        assert replies(c, 27)[27]['error']['code'] == -32800
        stats = c.quiet()
        assert stats['submittedChecks'] == 1 and not stats['failedRoots'], stats
        assert c.latest[entry.as_uri()]['version'] == 1 and len(c.latest[entry.as_uri()]['diagnostics']) == 1
        done('cancel-explicit-keeps-background-diagnostics', c)

        c, entry, _ = scenario('cancel-original-semantic', automatic=False)
        c.open(entry, BODY)
        c.batch([request('textDocument/documentSymbol', params(entry), 31),
                 request('xlang/check', params(entry, version=1), 'check'),
                 request('$/cancelRequest', dict(id=31))])
        rows = replies(c, 31, 'check')
        assert rows[31]['error']['code'] == -32800, rows[31]
        result = rows['check']['result']
        assert result['ok'] and result['checkId'] == 'check' and result['analysis']['builds'] == 1, result
        done('cancel-original-navigation-keeps-explicit-waiter', c)

        c, entry, _ = scenario('cancel-join-keep-navigation', automatic=False)
        c.open(entry, BODY)
        c.batch([request('textDocument/documentSymbol', params(entry), 51),
                 request('xlang/check', params(entry, version=1), 'cancelled'),
                 request('$/cancelRequest', dict(id='cancelled'))])
        rows = replies(c, 51, 'cancelled')
        assert rows['cancelled']['error']['code'] == -32800, rows['cancelled']
        assert any(symbol['name'] == 'main' for symbol in rows[51]['result']), rows[51]
        done('cancel-explicit-keeps-original-navigation', c)

        c, entry, _ = scenario('edited-during-shared')
        c.open(entry, ERROR)
        active(c)
        c.batch([request('xlang/check', params(entry, version=1), 'old'),
                 request('textDocument/didChange', dict(textDocument=dict(uri=entry.as_uri(), version=2),
                                                       contentChanges=[dict(text=GOOD)]))])
        assert replies(c, 'old')['old']['error']['code'] == -32801
        c.quiet()
        group = c.latest[entry.as_uri()]
        assert group['version'] == 2 and not group['diagnostics'], group
        done('content-change-cancels-joined-version', c)

        c, entry, member = scenario('member-fallback', project=True)
        c.open(entry, GOOD)
        c.open(member, ERROR)
        c.send('textDocument/diagnostic', params(member), 41)
        active(c)
        c.check(member, 1, 42)
        rows = replies(c, 41, 42)
        assert rows[42]['error']['code'] == -32001, rows[42]
        assert rows[41]['result']['kind'] == 'full' and len(rows[41]['result']['items']) == 1, rows[41]
        done('project-check-does-not-join-a-member-only-pull', c)

        assert digest(server) == report['serverSha256']
        report['status'] = 'passed'
    finally:
        for c, folder in clients:
            c.stop()
            (folder / 'transcript.json').write_text(json.dumps(c.transcript, ensure_ascii=False), encoding='utf-8')
            (folder / 'stderr.txt').write_text(c.stderr, encoding='utf-8')
        (output / 'result.json').write_text(json.dumps(report, indent=2) + '\n', encoding='utf-8')
    print(json.dumps(dict(status=report['status'], cases=len(report['cases']), version=report['version'])))


if __name__ == '__main__':
    main()
