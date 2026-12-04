"""Exercise standard xlang type hierarchy requests over native stdio."""
import argparse
import copy
import hashlib
import json
from pathlib import Path

from check_language_definitions import position
from check_lsp_analysis_configuration import LISTS, PROFILE
from check_lsp_automatic_diagnostics import AutomaticClient

PREPARE = 'textDocument/prepareTypeHierarchy'
SUBTYPES = 'typeHierarchy/subtypes'
SUPERTYPES = 'typeHierarchy/supertypes'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--server', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    server = args.server.resolve(strict=True)
    root = args.output.resolve()
    root.mkdir(parents=True)
    source, member, other, shadow, loose = [root / f'{name}.xl'
                                            for name in ('main', 'member', 'other', 'shadow', 'loose')]
    library = root / 'extlibs' / 'types.xl'
    library.parent.mkdir()
    library_text = ('\ufeffexport class 😀Root\r\nend\r\n'
                    'export class 😀Base extends 😀Root\r\n'
                    ' func read() as int\r\n return 1\r\n end\r\n'
                    ' func size() as int\r\n return 2\r\n end\r\nend\r\n'
                    'export protocol Reader\r\n func read() as int\r\n func size() as int\r\nend\r\n')
    import_text = 'import extlibs.types as api\n'
    main_text = (import_text + 'func through(api.Reader value) as int\n return value.read()+value.size()\nend\n'
                 'func main(...) as int\n auto item=api.😀Base()\n int scalar=1\n return through(item)+scalar\nend\n')
    child_text = import_text + 'class Child extends api.😀Base\nend\n'
    member_text = child_text + 'class Grandchild extends Child\nend\n'
    standalone_text = import_text + 'class Loose extends api.😀Base\nend\n'
    shadow_text = 'class 😀Base\nend\nclass Unrelated extends 😀Base\nend\n'
    for path, text in ((source, main_text), (member, member_text), (other, child_text),
                       (shadow, shadow_text), (loose, standalone_text), (library, library_text)):
        path.write_bytes(text.encode())

    def project(name, entry, members):
        lists = {key: [] for key in LISTS}
        lists['members'] = [p.as_posix() for p in members]
        return dict(schema=1, kind='project', project=(root / name).as_posix(), configuration='Debug',
                    entry=entry.as_posix(), directory=root.as_posix(), analysisProfile=PROFILE,
                    targetKind='exe', packagePath=None, lists=lists)

    projects = [project('A.xlp', source, [source, member, library]),
                project('B.xlp', other, [other, member]), project('C.xlp', shadow, [shadow])]
    catalog = dict(schema=2, projects=projects, selectedProject=projects[0]['project'],
                   packagePath=None, standaloneRoots=[loose.as_posix()], complete=True)
    clients = []
    cases = []
    report = dict(status='failed', serverSha256=hashlib.sha256(server.read_bytes()).hexdigest(), cases=cases)

    def connect(configured=True, native=True, discover=False):
        client = AutomaticClient(server, root / 'missing-xl.exe', root)
        clients.append(client)
        options = dict(automaticDiagnostics=False, checkOnSave=False, workspaceSymbolBackgroundIndex=False)
        if configured:
            options['analysisConfiguration'] = dict(epoch=1, catalog=catalog)
        if not native:
            options['completionBackend'] = 'cli'
        init = dict(capabilities={'textDocument': {'typeHierarchy': {}}}, initializationOptions=options)
        if discover:
            init['workspaceFolders'] = [{'uri': root.as_uri(), 'name': root.name}]
        client.send('initialize', init, 1)
        reply, _ = client.reply(1)
        assert reply['result']['capabilities'].get('typeHierarchyProvider') is (True if native else None), reply
        if not discover:
            client.send('initialized', {})
        return client

    def params(path, text, needle, skip=0):
        return dict(textDocument={'uri': path.as_uri()}, position=position(text, text.index(needle) + skip))

    def query(client, method, payload, *, error=None, rid=None):
        if rid is None:
            client.request += 1
            rid = client.request
        client.send(method, payload, rid)
        reply, _ = client.reply(rid)
        assert reply['id'] == rid and type(reply['id']) is type(rid), reply
        if error is not None:
            assert reply.get('error', {}).get('code') == error, reply
            return None
        assert 'error' not in reply, reply
        return reply['result']

    def check_item(item, path, text, name, kind=5):
        start = text.index(name)
        assert item['name'] == name and item['uri'] == path.as_uri() and item['kind'] == kind, item
        assert item['selectionRange'] == {'start': position(text, start), 'end': position(text, start + len(name))}, item
        assert item['range']['end']['line'] > item['selectionRange']['end']['line'], item
        assert item['data']['schema'] == 2, item

    def sources(rows):
        return {(row['uri'], row['name']) for row in rows}

    base_params = params(library, library_text, '😀Base')
    try:
        client = connect()
        client.open(library, library_text, 1)
        base, = query(client, PREPARE, base_params, rid='类型😀-\"')
        check_item(base, library, library_text, '😀Base')
        assert base['data']['prefix'] == 1 and base['data']['origin'] == library.as_uri(), base
        cases.append('opened-type-binds-through-configured-entry-with-utf16-coordinates')

        children = query(client, SUBTYPES, {'item': base}, rid=-(2**63))
        expected = {(member.as_uri(), 'Child'), (other.as_uri(), 'Child'), (loose.as_uri(), 'Loose')}
        assert len(children) == 3 and sources(children) == expected, children
        cases.append('closed-subtypes-merge-direct-edges-across-projects-and-standalone-roots')

        assert query(client, SUBTYPES, {'item': base}) == children
        stats = client.call('xlang/referenceStats')
        assert stats['captured'] == 0 and stats['reused'] >= 3 and stats['encodedFrameBytes'] > 0, stats
        cases.append('warm-expansion-reuses-guarded-graphs-and-worker-frame')

        parents = query(client, SUPERTYPES, {'item': base})
        assert sources(parents) == {(library.as_uri(), '😀Root'), (library.as_uri(), 'Reader')}, parents
        for item in parents:
            check_item(item, library, library_text, item['name'], kind=11 if item['name'] == 'Reader' else 5)
            assert base in query(client, SUBTYPES, {'item': item})
        child = next(item for item in children if item['uri'] == member.as_uri())
        grandchild, = query(client, SUBTYPES, {'item': child})
        check_item(grandchild, member, member_text, 'Grandchild')
        assert query(client, SUPERTYPES, {'item': grandchild}) == [child]
        assert query(client, SUBTYPES, {'item': grandchild}) == []
        cases.append('direct-supertype-protocol-witness-and-expand-returned-items')

        changed = child_text.replace('😀Base', '😀Root')
        client.open(other, changed, 2)
        assert sources(query(client, SUBTYPES, {'item': base})) == expected - {(other.as_uri(), 'Child')}
        assert client.call('xlang/referenceStats')['captured'] == 1
        old_other = next(item for item in children if item['uri'] == other.as_uri())
        query(client, SUPERTYPES, {'item': old_other}, error=-32801)
        client.send('textDocument/didClose', {'textDocument': {'uri': other.as_uri()}})
        assert query(client, SUBTYPES, {'item': base}) == children
        cases.append('unsaved-inheritance-edit-recaptures-only-affected-provider-and-rejects-old-item')

        client.send('textDocument/didClose', {'textDocument': {'uri': library.as_uri()}})
        query(client, SUBTYPES, {'item': base}, error=-32801)
        disk_text = library_text.removeprefix('\ufeff')
        disk_base, = query(client, PREPARE, params(library, disk_text, '😀Base'))
        check_item(disk_base, library, disk_text, '😀Base')
        assert disk_base['data']['sha256'] == base['data']['sha256'] and disk_base['data']['prefix'] == 0
        old_bytes = library.read_bytes()
        library.write_bytes(old_bytes.replace(b'return 1', b'return 3'))
        query(client, SUBTYPES, {'item': disk_base}, error=-32801)
        library.write_bytes(old_bytes)
        assert sources(query(client, SUBTYPES, {'item': disk_base})) == expected
        cases.append('disk-digest-and-open-bom-fence-stale-items')

        bad = copy.deepcopy(disk_base)
        bad['data']['schema'] = 1
        query(client, SUBTYPES, {'item': bad}, error=-32602)
        query(client, SUPERTYPES, {'item': {'uri': library.as_uri()}}, error=-32602)
        assert query(client, PREPARE, params(source, main_text, 'scalar=1')) is None
        query(client, PREPARE, params(library, disk_text, '😀Root') | {'position': {'line': 0, 'character': 14}},
              error=-32602)
        cases.append('invalid-closed-position-and-foreign-hierarchy-data-rejected')

        client.open(other, child_text, 10)
        for method, payload, error in [
            ('$/cancelRequest', {'id': 'pending'}, -32800),
            ('textDocument/didChange', {'textDocument': {'uri': other.as_uri(), 'version': 11},
                                        'contentChanges': [{'text': changed}]}, -32801),
            ('workspace/didChangeConfiguration', {'settings': {'xlang': {
                'analysisConfiguration': {'epoch': 2, 'catalog': catalog}}}}, -32801),
        ]:
            client.batch([dict(jsonrpc='2.0', method=SUBTYPES, params={'item': disk_base}, id='pending'),
                          dict(jsonrpc='2.0', method=method, params=payload)])
            reply, _ = client.reply('pending')
            assert reply.get('error', {}).get('code') == error, reply
            cases.append('publication-fenced-by-' + method)

        standalone = connect(configured=False)
        item, = query(standalone, PREPARE, params(source, main_text, 'item=api.😀Base'))
        assert sources(query(standalone, SUPERTYPES, {'item': item})) == sources(parents)
        cases.append('unconfigured-closed-file-resolves-imported-type-hierarchy')

        for name, entry, members in (('A', source, [member, library]), ('B', other, [member]), ('C', shadow, [])):
            (root / f'{name}.xlp').write_text(json.dumps(dict(
                format='xlang-project-1', entry=entry.name,
                ide={'files': [{'id': file.stem, 'path': file.relative_to(root).as_posix()} for file in members]},
            )), encoding='utf8')
        (root / 'types.xlw').write_text(json.dumps(dict(
            format='xlang-workspace-1', name='types',
            projects=[{'id': name, 'path': f'{name}.xlp'} for name in ('A', 'B', 'C')],
            files=[{'id': 'loose', 'path': loose.name}],
        )), encoding='utf8')
        detected = connect(configured=False, discover=True)
        detected.batch([dict(jsonrpc='2.0', method='initialized', params={}),
                        dict(jsonrpc='2.0', method=PREPARE, id='discovery',
                             params=params(library, disk_text, '😀Base'))])
        discovered, _ = detected.reply('discovery')
        detected_base, = discovered['result']
        assert detected_base == disk_base and sources(query(detected, SUBTYPES, {'item': detected_base})) == expected
        cases.append('prepare-waits-for-automatic-workspace-discovery')

        cli = connect(configured=False, native=False)
        query(cli, PREPARE, params(source, main_text, 'item=api.😀Base'), error=-32601)
        query(cli, SUBTYPES, {'item': disk_base}, error=-32601)
        cases.append('cli-mode-does-not-publish-type-hierarchy')
        report['status'] = 'passed'
    finally:
        for index, client in enumerate(clients):
            stderr = client.stop()
            (root / f'client-{index}.json').write_text(json.dumps(client.transcript, ensure_ascii=False, indent=2) + '\n',
                                                      encoding='utf8')
            (root / f'client-{index}.stderr').write_text(stderr, encoding='utf8')
        (root / 'result.json').write_text(json.dumps(report, ensure_ascii=False, indent=2) + '\n', encoding='utf8')
    print(f'PASS {len(cases)} native type hierarchy protocol scenarios')


if __name__ == '__main__':
    main()
