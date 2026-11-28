"""Validate the standard native call hierarchy over real stdio."""
import argparse
import copy
import hashlib
import json
from pathlib import Path

from check_language_definitions import position
from check_lsp_analysis_configuration import LISTS, PROFILE
from check_lsp_automatic_diagnostics import AutomaticClient


PREPARE = 'textDocument/prepareCallHierarchy'
INCOMING = 'callHierarchy/incomingCalls'
OUTGOING = 'callHierarchy/outgoingCalls'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--server', required=True, type=Path)
    parser.add_argument('--output', required=True, type=Path)
    args = parser.parse_args()
    server = args.server.resolve(strict=True)
    root = args.output.resolve()
    root.mkdir(parents=True)
    source = root / 'main-调用😀.xl'
    closed = root / 'member.xl'
    other = root / 'other.xl'
    shadow = root / 'shadow.xl'
    loose = root / 'loose.xl'
    library = root / 'extlibs' / 'api.xl'
    library.parent.mkdir()
    first_call = 'api.choose(1)'
    second_call = 'api.choose(2)'
    text_call = 'api.choose("x")'
    body = ('\ufeffimport extlibs.api as api\r\n'
            'func main(...) as int\r\n'
            ' string label = "😀"; return ' + first_call + '+' + second_call + '+' + text_call + '\r\nend\r\n')
    one_call = 'import extlibs.api as api\nfunc main(...) as int\n return api.choose(3)\nend\n'
    lib_body = ('\ufeffexport func choose(int value) as int\r\n return twice(value)\r\nend\r\n'
                'export func choose(string value) as int\r\n return 9\r\nend\r\n'
                'func twice(int value) as int\r\n return value+1\r\nend\r\n')
    for path, content in ((source, body), (closed, one_call), (other, one_call), (loose, one_call),
                          (library, lib_body), (shadow, 'func choose(int value) as int\n return value\nend\n'
                                                        'func main(...) as int\n return choose(3)\nend\n')):
        path.write_bytes(content.encode())

    def project(name, entry, members):
        lists = {key: [] for key in LISTS}
        lists['members'] = [p.as_posix() for p in members]
        return dict(schema=1, kind='project', project=(root / name).as_posix(), configuration='Debug',
                    entry=entry.as_posix(), directory=root.as_posix(), analysisProfile=PROFILE,
                    targetKind='exe', packagePath=None, lists=lists)

    projects = [project('A.xlp', source, [source, closed]), project('B.xlp', other, [other, closed]),
                project('C.xlp', shadow, [shadow])]
    catalog = dict(schema=2, projects=projects, selectedProject=projects[0]['project'], packagePath=None,
                   standaloneRoots=[loose.as_posix()], complete=True)
    cases = []
    clients = []
    evidence = dict(status='failed', serverSha256=hashlib.sha256(server.read_bytes()).hexdigest(), cases=cases)

    def connect(*, configured=True, native=True, discover=False):
        client = AutomaticClient(server, root / 'missing-xl.exe', root)
        clients.append(client)
        options = dict(automaticDiagnostics=False, checkOnSave=False, workspaceSymbolBackgroundIndex=False)
        if configured:
            options['analysisConfiguration'] = dict(epoch=1, catalog=catalog)
        if not native:
            options['completionBackend'] = 'cli'
        parameters = dict(capabilities={'textDocument': {'callHierarchy': {'dynamicRegistration': False}}},
                          initializationOptions=options)
        if discover:
            parameters['workspaceFolders'] = [{'uri': root.as_uri(), 'name': root.name}]
        client.send('initialize', parameters, 1)
        reply, _ = client.reply(1)
        assert reply['result']['capabilities'].get('callHierarchyProvider') is (True if native else None), reply
        if not discover:
            client.send('initialized', {})
        return client

    def params(path, caret):
        return dict(textDocument={'uri': path.as_uri()}, position=caret)

    def request(client, method, data, *, rid=None, error=None):
        if rid is None:
            client.request += 1
            rid = client.request
        client.send(method, data, rid)
        reply, _ = client.reply(rid)
        assert type(reply['id']) is type(rid) and reply['id'] == rid, reply
        if error is not None:
            assert reply.get('error', {}).get('code') == error, reply
            return None
        assert 'error' not in reply, reply
        return reply['result']

    def check_item(item, path, name, declaration, at):
        selection = dict(start=position(declaration, at), end=position(declaration, at + len(name)))
        assert item['uri'] == path.as_uri() and item['name'] == name and item['kind'] == 12, item
        assert item['selectionRange'] == selection and item['range']['end']['line'] > selection['end']['line'], item
        assert len(item['data']['sha256']) == 64, item

    call_params = params(source, position(body, body.index(first_call) + len('api.')))
    closed_lib = lib_body.removeprefix('\ufeff')
    libs = closed_lib.encode()
    try:
        client = connect()
        anchor, = request(client, PREPARE, call_params, rid='准备😀-"\\"')
        check_item(anchor, library, 'choose', closed_lib, closed_lib.index('choose(int'))
        assert anchor['data']['sha256'] == hashlib.sha256(libs).hexdigest()
        assert anchor['data']['origin'] == source.as_uri() and anchor['data']['prefix'] == 0, anchor
        cases.append('closed-cursor-finds-original-overload-in-bom-normalized-file')

        rows = request(client, INCOMING, {'item': anchor}, rid=-(2**63))
        expected = {p.as_uri() for p in (source, closed, other, loose)}
        assert len(rows) == 4 and {row['from']['uri'] for row in rows} == expected, rows
        main = next(row for row in rows if row['from']['uri'] == source.as_uri())
        assert main['fromRanges'] == [
            {'start': position(body, body.index(call)), 'end': position(body, body.index(call) + len(call))}
            for call in (first_call, second_call)], main
        assert all(len(row['fromRanges']) == 1 for row in rows if row is not main), rows
        cases.append('incoming-uses-full-utf16-call-sites-and-deduplicates-projects')

        warm = request(client, INCOMING, {'item': anchor})
        stats = client.call('xlang/referenceStats')
        assert warm == rows and stats['captured'] == 0 and stats['reused'] >= 4 and stats['encodedFrameBytes'] > 0, stats
        cases.append('warm-expansion-reuses-guarded-graphs-and-worker-frame')

        for rid in ('', '调用方😀-"\\\n', 'a' * 65535, 2**63 - 1):
            assert request(client, INCOMING, {'item': anchor}, rid=rid) == rows
        cases.append('framed-expansion-preserves-boundary-and-escaped-request-ids')

        outgoing, = request(client, OUTGOING, {'item': anchor})
        check_item(outgoing['to'], library, 'twice', lib_body, lib_body.index('twice(int'))
        assert outgoing['fromRanges'] == [
            {'start': position(lib_body, lib_body.index('twice(value)')),
             'end': position(lib_body, lib_body.index('twice(value)') + len('twice(value)'))}], outgoing
        rebound, = request(client, INCOMING, {'item': outgoing['to']})
        assert rebound['from'] == anchor and request(client, OUTGOING, {'item': outgoing['to']}) == [], rebound
        peer = next(row['from'] for row in rows if row['from']['uri'] == closed.as_uri())
        assert request(client, OUTGOING, {'item': peer})[0]['to'] == anchor
        cases.append('expand-returned-callee-and-closed-shared-caller-in-both-directions')

        client.open(library, lib_body, 1)
        request(client, INCOMING, {'item': anchor}, error=-32801)
        open_anchor, = request(client, PREPARE, call_params)
        check_item(open_anchor, library, 'choose', lib_body, lib_body.index('choose(int'))
        assert open_anchor['data']['sha256'] == anchor['data']['sha256'] and open_anchor['data']['prefix'] == 1
        assert len(request(client, INCOMING, {'item': open_anchor})) >= len(rows)
        client.send('textDocument/didClose', {'textDocument': {'uri': library.as_uri()}})
        assert request(client, INCOMING, {'item': anchor}) == rows
        cases.append('open-overlay-bom-shifts-declaration-and-invalidates-closed-coordinate-token')

        modified = one_call.replace('api.choose(3)', 'api.choose(3)+api.choose(4)')
        client.open(other, modified, 2)
        changed = request(client, INCOMING, {'item': anchor})
        current_peer = next(row for row in changed if row['from']['uri'] == other.as_uri())
        assert len(current_peer['fromRanges']) == 2 and client.call('xlang/referenceStats')['captured'] == 1, changed
        obsolete_peer = next(row['from'] for row in rows if row['from']['uri'] == other.as_uri())
        request(client, OUTGOING, {'item': obsolete_peer}, error=-32801)
        assert request(client, OUTGOING, {'item': current_peer['from']})[0]['to'] == anchor
        cases.append('only-edited-provider-recaptured-and-its-old-item-rejected')

        previous = library.read_bytes()
        library.write_bytes(previous.replace(b'value+1', b'value+2'))
        request(client, INCOMING, {'item': anchor}, error=-32801)
        library.write_bytes(previous)
        assert request(client, INCOMING, {'item': anchor}) == changed
        cases.append('same-length-disk-edit-rejects-old-declaration-digest')

        bad = copy.deepcopy(anchor)
        bad['data']['prefix'] = 1
        request(client, INCOMING, {'item': bad}, error=-32801)
        bad['data']['sha256'] = '1' * 63
        request(client, INCOMING, {'item': bad}, error=-32602)
        request(client, OUTGOING, {'item': {'uri': library.as_uri()}}, error=-32602)
        cases.append('missing-and-malformed-data-rejected-and-bom-state-checked')

        assert request(client, PREPARE, params(source, position(body, body.index('"😀"')))) == []
        client.open(source, body, 1)
        request(client, PREPARE, params(source, position(body, body.index('😀')) | {
            'character': position(body, body.index('😀'))['character'] + 1}), error=-32602)
        cases.append('non-callable-is-empty-and-half-surrogate-is-invalid')

        for method, payload, error in [
            ('$/cancelRequest', {'id': 'pending'}, -32800),
            ('textDocument/didChange', {'textDocument': {'uri': source.as_uri(), 'version': 2},
                                        'contentChanges': [{'text': body + '\r\n'}]}, -32801),
            ('workspace/didChangeConfiguration', {'settings': {'xlang': {'analysisConfiguration':
                                                                         {'epoch': 2, 'catalog': catalog}}}}, -32801),
        ]:
            client.batch([dict(jsonrpc='2.0', method=INCOMING, params={'item': anchor}, id='pending'),
                          dict(jsonrpc='2.0', method=method, params=payload)])
            reply, _ = client.reply('pending')
            assert reply.get('error', {}).get('code') == error, reply
            cases.append('pending-expansion-fenced-by-' + method)

        standalone = connect(configured=False)
        solo, = request(standalone, PREPARE, call_params)
        callers, = request(standalone, INCOMING, {'item': solo})
        assert callers['from']['uri'] == source.as_uri()
        assert request(standalone, OUTGOING, {'item': callers['from']})
        cases.append('closed-standalone-can-expand-imported-declarations')

        for manifest, entry, members in (('A.xlp', source, [closed]), ('B.xlp', other, [closed]), ('C.xlp', shadow, [])):
            (root / manifest).write_text(json.dumps({
                'format': 'xlang-project-1', 'entry': entry.name,
                'ide': {'files': [{'id': p.stem, 'path': p.name} for p in members]},
            }, ensure_ascii=False), encoding='utf8')
        (root / 'work.xlw').write_text(json.dumps({
            'format': 'xlang-workspace-1', 'name': 'calls',
            'projects': [{'id': name, 'path': name + '.xlp'} for name in ('A', 'B', 'C')],
            'files': [{'id': 'loose', 'path': loose.name}],
        }), encoding='utf8')
        detected = connect(configured=False, discover=True)
        detected.batch([dict(jsonrpc='2.0', method='initialized', params={}),
                        dict(jsonrpc='2.0', method=PREPARE, params=call_params, id='discovery')])
        discovered, _ = detected.reply('discovery')
        discovered_anchor, = discovered['result']
        assert discovered_anchor == anchor and request(detected, INCOMING, {'item': discovered_anchor}) == rows
        cases.append('prepare-waits-for-automatic-workspace-discovery')

        cli = connect(configured=False, native=False)
        request(cli, PREPARE, call_params, error=-32601)
        request(cli, OUTGOING, {'item': anchor}, error=-32601)
        cases.append('cli-backend-does-not-advertise-or-run-call-hierarchy')
        evidence['status'] = 'passed'
    finally:
        for index, client in enumerate(clients):
            stderr = client.stop()
            (root / f'client-{index}.json').write_text(json.dumps(client.transcript, ensure_ascii=False, indent=2) + '\n', encoding='utf8')
            (root / f'client-{index}.stderr').write_text(stderr, encoding='utf8')
        (root / 'result.json').write_text(json.dumps(evidence, ensure_ascii=False, indent=2) + '\n', encoding='utf8')
    print(f'PASS {len(cases)} native call hierarchy protocol scenarios')


if __name__ == '__main__':
    main()
