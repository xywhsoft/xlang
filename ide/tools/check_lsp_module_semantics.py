"""Verify real multi-file semantic reuse through the configured stdio actor.

Native fixtures compare the complete AST/index/IR against fresh checks. This
suite additionally proves actual server work, version/source fencing and
current navigation with both an opened and a closed project entry.
"""
from __future__ import annotations
import argparse
import hashlib
import json
from pathlib import Path
import time
from check_lsp_automatic_diagnostics import AutomaticClient
from check_lsp_analysis_configuration import LISTS, PROFILE
from check_language_definitions import position


def source(count, value, shifted):
    header = '\ufeff' + ('// 中文😀\r\n\r\n' if shifted else '')
    identity = 'func identity(int value) as int\r\n return value\r\nend\r\n'
    functions = ''
    for i in range(count):
        expression = 'identity(local)' if i % 2 else 'local'
        functions += (f'func work_{i}(int value) as int\r\n int local = value+{i}\r\n'
            ' if local > 0 then\r\n' + f' local = {expression}+1\r\n' * 12 +
            ' else\r\n' + f' local = {expression}-1\r\n' * 12 +
            ' end\r\n return local\r\nend\r\n')
    return header + identity + functions + f'export func compute(int value) as int\r\n return identity(value)+{value}\r\nend\r\n'


def initialize(client, entry, members, directory, *, background_workspace_symbols=None,
               automatic_diagnostics=False, experimental=None):
    lists = {key: [] for key in LISTS}
    lists['members'] = [p.as_posix() for p in members]
    context = dict(schema=1, kind='project', project=(directory/'project.xlp').as_posix(),
        configuration='debug', entry=entry.as_posix(), directory=directory.as_posix(),
        analysisProfile=PROFILE, targetKind='exe', packagePath='', lists=lists)
    options = dict(automaticDiagnostics=automatic_diagnostics, checkOnSave=False,
        analysisConfiguration=dict(epoch=1, catalog=dict(schema=1,
            projects=[context], selectedProject=context['project'], packagePath='')))
    if background_workspace_symbols is not None:
        options['backgroundWorkspaceSymbols'] = background_workspace_symbols
    text_document = dict(documentSymbol=dict(hierarchicalDocumentSymbolSupport=True))
    if automatic_diagnostics:
        text_document['publishDiagnostics'] = dict(versionSupport=True)
    capabilities = dict(textDocument=text_document)
    if experimental is not None:
        capabilities['experimental'] = experimental
    client.send('initialize', dict(capabilities=capabilities, initializationOptions=options), 1)
    reply, _ = client.reply(1)
    assert 'error' not in reply, reply
    client.send('initialized', {})
    return reply['result']


def checked(client, path, version):
    until = time.monotonic() + 30
    while True:
        client.request += 1
        client.send('xlang/check', dict(textDocument=dict(uri=path.as_uri()), version=version), client.request)
        reply, _ = client.reply(client.request)
        if reply.get('error', {}).get('code') != -32001:
            break
        assert time.monotonic() < until, reply
        time.sleep(.001)
    assert 'error' not in reply, reply
    result = reply['result']
    assert result['version'] == version and result['analysisContext']['epoch'] == 1, result
    return result


def check_mixed_member_edits(server, directory):
    directory.mkdir()
    entry, left, right = (directory / name for name in ('main.xl', 'member_left.xl', 'member_right.xl'))
    entry_body = ('import member_left\nimport member_right\nfunc main(...) as int\n'
                  ' return member_left.compute(3)+member_right.compute(4)\nend\n')
    count = 256
    member = source(count, 0, True) + '// 编辑 😀\r\n'
    client = AutomaticClient(server, directory / 'absent/xl.exe', directory)
    try:
        initialize(client, entry, (entry, left, right), directory, background_workspace_symbols=False)
        client.open(entry, entry_body)
        client.open(left, member)
        client.open(right, member)
        assert checked(client, entry, 1)['ok']

        current = member
        def edit(version, old, new):
            nonlocal current
            start = current.rindex(old)
            span = dict(start=position(current, start), end=position(current, start + len(old)))
            client.send('textDocument/didChange', dict(textDocument=dict(uri=left.as_uri(), version=version),
                        contentChanges=[dict(range=span, text=new)]))
            current = current[:start] + new + current[start + len(old):]
            result = checked(client, entry, 1)
            document = next(d for d in result['documents'] if Path(d['path']) == left)
            assert document['origin'] == 'overlay' and document['version'] == version, document
            return result

        assert edit(2, 'return identity(value)+0', 'return identity(value)+11')['ok']
        comment = edit(3, '// 编辑 😀', '// 编辑 😀 当前草稿')
        syntax = comment['analysis']['lastBuildModuleSyntax']
        assert comment['ok'] and not syntax['full'] and syntax['reused'] == count + 2, syntax
        assert checked(client, entry, 1)['analysis']['cacheHits'] > comment['analysis']['cacheHits']
        declaration = edit(4, 'return identity(value)+11', 'int checkpoint = identity(value)+11\r\n return checkpoint')
        assert declaration['ok'] and declaration['semanticDefinitions']
        invalid = edit(5, 'return checkpoint', 'return "错误😀"')
        assert not invalid['ok'] and invalid['count'] == 1, invalid['diagnostics']
        assert Path(invalid['diagnostics'][0]['file']) == left, invalid['diagnostics']
        repaired = edit(6, 'return "错误😀"', 'return checkpoint')
        assert repaired['ok'] and not repaired['count'] and repaired['semanticDefinitions']
        bad_work = invalid['analysis']['lastBuildMaterialization']
        good_work = repaired['analysis']['lastBuildMaterialization']
        # The initial failed check may copy headers before retrying. It must
        # not copy an entire unchanged imported module before that retry.
        assert 0 < good_work['nodes'] and 0 < bad_work['nodes'] <= good_work['nodes'] * 11 // 10, (bad_work, good_work)
        return dict(invalid=bad_work, repaired=good_work, commentSyntax=syntax)
    finally:
        client.stop()
        assert client.process.returncode == 0


def check_member_lifecycle(server, directory, *, quoted=False):
    directory.mkdir()
    entry, left, right, first_dep, second_dep = (directory / name for name in
        ('main.xl', 'member_left.xl', 'member_right.xl', 'picked_a.xl', 'picked_b.xl'))
    entry_body = 'import member_left\nimport member_right\nfunc main(...) as int\n return member_left.compute(3)+member_right.compute(4)\nend\n'
    if quoted:
        entry_body = entry_body.replace('import member_left', 'import "./member_left.xl" as member_left')
    shared = source(32, 0, True)
    left_body = '\ufeffimport picked_a\r\n' + shared[1:].replace('return identity(value)+0',
                                                                      'return identity(value)+picked_a.selected()')
    for path, text in ((left, left_body), (first_dep, 'export func selected() as int\n return 3\nend\n'),
                       (second_dep, 'export func selected() as int\n return 8\nend\n')):
        path.write_bytes(text.encode('utf8'))

    client = AutomaticClient(server, directory/'absent/xl.exe', directory)
    observations = []
    def check(label, origin, previous=None, reuse=False):
        result = checked(client, entry, 1)
        assert result['ok'] and not result['diagnostics'] and result['semanticDefinitions'], result
        current = next(row for row in result['documents'] if Path(row['path'])==left)
        assert current['origin']==origin and current.get('version')==(1 if origin=='overlay' else None), current
        work = result['analysis']
        if previous is not None:
            assert work['semanticContextHits']==previous['semanticContextHits']+int(reuse), (label,work)
            if reuse:
                assert work['semanticFunctionsReused']>=previous['semanticFunctionsReused']+32, (label,work)
        observations.append(dict(phase=label, origin=origin, hits=work['semanticContextHits'],
                                 reused=work['semanticFunctionsReused'], checked=work['semanticFunctionsChecked']))
        return work

    def close_left():
        client.send('textDocument/didClose', dict(textDocument=dict(uri=left.as_uri())))

    try:
        initialize(client,entry,(entry,left,right),directory,background_workspace_symbols=False)
        client.open(entry,entry_body)
        client.open(left,left_body)
        client.open(right,shared)
        opened = check('initial','overlay')
        close_left()
        disk = check('clean-disk','disk',opened,reuse=True)
        edited = left_body.replace('picked_a.selected()', 'picked_a.selected()+11')
        client.open(left,edited)
        reopened = check('edited-overlay','overlay',disk,reuse=True)
        close_left()
        disk = check('disk-after-unsaved-edit','disk',reopened,reuse=True)

        changed = edited.replace('picked_a','picked_b')
        client.open(left,changed)
        resolved = check('different-dependency','overlay',disk)
        at = changed.index('selected()')
        definition = client.call('textDocument/definition',dict(textDocument=dict(uri=left.as_uri()),
            version=1,position=position(changed,at)))
        assert definition['uri']==second_dep.as_uri(),definition

        close_left()
        client.open(left,changed)
        replacement = check('same-body-new-editor-identity','overlay',resolved,reuse=True)
        close_left()
        client.open(left,edited)
        check('different-body-new-editor-identity','overlay',replacement)
        return observations
    finally:
        client.stop()
        assert client.process.returncode==0


def check_explicit_source_import(server, directory):
    directory.mkdir()
    entry = directory / 'main.xl'
    member = directory / '模块.XL'
    entry_body = 'import "./模块.XL" as library\nfunc main(...) as int\n return library.value()\nend\n'
    disk = 'export func value() as int\r\n return 3\r\nend\r\n'
    draft = ('\ufeff// 未保存 😀\r\n\r\n' + disk.replace('return 3', 'return 4') +
             'export func draft_only() as int\r\n return 5\r\nend\r\n')
    member.write_bytes(disk.encode('utf8'))
    client = AutomaticClient(server, directory / 'absent/xl.exe', directory)
    observations = []

    def check_snapshot(phase, origin, version, body, good=True):
        result = checked(client, entry, 1)
        assert result['ok'] is good and result['count'] == int(not good), result
        current = next(row for row in result['documents'] if Path(row['path']) == member)
        assert current['origin'] == origin and current.get('version') == version, current
        if origin == 'disk':
            assert current['input']['kind'] == 1, current
        normalized = body.replace('\r\n', '\n').encode('utf8')
        assert current['normalizedSha256'] == hashlib.sha256(normalized).hexdigest(), current
        if not good:
            assert Path(result['diagnostics'][0]['file']) == member, result['diagnostics']
        observations.append(dict(phase=phase, origin=origin, version=version, diagnostics=result['count']))

    def cursor(method, offset):
        return client.call('textDocument/' + method, dict(textDocument=dict(uri=entry.as_uri()),
                           version=1, position=position(entry_body, offset)))

    def definition(body, path=member):
        target = cursor('definition', entry_body.index('value()'))
        assert target['uri'] == path.as_uri() and target['range']['start'] == position(body, body.index('value()')), target

    member_cursor = entry_body.index('value()')
    try:
        initialize(client, entry, (entry, member), directory, background_workspace_symbols=False)
        client.open(entry, entry_body)
        check_snapshot('disk', 'disk', None, disk)
        definition(disk)

        client.open(member, draft, 7)
        completion = cursor('completion', member_cursor)
        assert completion['available'] and {'value', 'draft_only'} <= {item['label'] for item in completion['items']}, completion
        check_snapshot('draft', 'overlay', 7, draft)
        definition(draft)

        invalid = draft.replace('return 4', 'return "错误"')
        client.change(member, invalid, 8)
        check_snapshot('invalid', 'overlay', 8, invalid, good=False)
        completion = cursor('completion', member_cursor)
        assert completion['available'] and 'draft_only' in {item['label'] for item in completion['items']}, completion

        client.change(member, draft, 9)
        check_snapshot('repaired', 'overlay', 9, draft)
        client.send('textDocument/didClose', dict(textDocument=dict(uri=member.as_uri())))
        check_snapshot('closed', 'disk', None, disk)
        definition(disk)
        completion = cursor('completion', member_cursor)
        assert completion['available'] and [item['label'] for item in completion['items']] == ['value'], completion
        assert member.read_bytes() == disk.encode('utf8')

        invalid_disk = b'\xff\xfe\x00\x00'
        member.write_bytes(invalid_disk)
        client.open(member, draft, 1)
        check_snapshot('editor-over-unreadable-disk-text', 'overlay', 1, draft)
        assert member.read_bytes() == invalid_disk
        client.send('textDocument/didClose', dict(textDocument=dict(uri=member.as_uri())))

        member.unlink()
        client.open(member, draft, 1)
        check_snapshot('editor-only', 'overlay', 1, draft)
        definition(draft)

        client.send('textDocument/didClose', dict(textDocument=dict(uri=member.as_uri())))
        package_api = directory / 'package_api.xl'
        package_api.write_bytes(disk.encode('utf8'))
        member.write_text(json.dumps(dict(format='xlang-package-1', name='fixture_package', version='1.0.0',
            abiVersion='1', kind='source', artifact=dict(kind='source', xlSources=[package_api.name]),
            dependencies=[], links=[], loadlibs=[])), encoding='utf8')
        packaged = checked(client, entry, 1)
        assert packaged['ok'] and not packaged['diagnostics'], packaged
        definition(disk, package_api)
        observations.append(dict(phase='selected-package', origin='disk', version=None, diagnostics=0))

        client.open(member, draft, 1)
        check_snapshot('source-over-selected-package', 'overlay', 1, draft)
        definition(draft)
        return observations
    finally:
        assert not client.stop() and client.process.returncode == 0


def check_batch_member_lifecycle(server, directory, *, disk_entry=False):
    directory.mkdir()
    entry, left, right, extra = (directory/name for name in ('main.xl', '左.xl', 'member_right.xl', 'picked.xl'))
    entry_body = ('import "./左.xl" as member_left\nimport member_right\nfunc main(...) as int\n'
                  ' return member_left.compute(3)+member_right.compute(4)\nend\n')
    anchor = directory/'editor_anchor.xl' if disk_entry else entry
    disk = source(32, 0, True)
    left_draft, right_draft = source(32, 11, True), source(32, 19, True)
    changed = '\ufeffimport picked\r\n' + left_draft[1:].replace('return identity(value)+11',
                                                              'return identity(value)+picked.selected()')
    left.write_bytes(disk.encode('utf8'))
    right.write_bytes(disk.encode('utf8'))
    extra.write_bytes(b'export func selected() as int\n return 8\nend\n')
    client = AutomaticClient(server, directory/'absent/xl.exe', directory)
    rows = []
    previous = None

    def check(phase, versions, bodies, reuse):
        nonlocal previous
        result = checked(client, anchor, 1)
        assert result['ok'] and not result['count'] and result['semanticDefinitions'], result
        assert result['retainedEntry'] and result['entryOpen'] is not disk_entry, result
        if disk_entry:
            root = next(row for row in result['documents'] if Path(row['path']) == entry)
            assert root['origin'] == 'disk' and root.get('version') is None, root
            assert root['normalizedSha256'] == hashlib.sha256(entry_body.encode('utf8')).hexdigest(), root
        for path, version, body in zip((left, right), versions, bodies):
            row = next(item for item in result['documents'] if Path(item['path']) == path)
            assert row['origin'] == ('disk' if version is None else 'overlay') and row.get('version') == version, row
            normalized = body.replace('\r\n', '\n')
            if version is None:
                normalized = normalized.removeprefix('\ufeff')
            assert row['normalizedSha256'] == hashlib.sha256(normalized.encode('utf8')).hexdigest(), row
        work = result['analysis']
        if previous is not None:
            assert work['semanticContextHits'] == previous['semanticContextHits'] + int(reuse), (phase, work)
            if reuse:
                assert work['semanticFunctionsReused'] >= previous['semanticFunctionsReused'] + 60, (phase, work)
        previous = work
        rows.append(dict(phase=phase, versions=versions, contextHits=work['semanticContextHits'],
                         checked=work['semanticFunctionsChecked'], reused=work['semanticFunctionsReused']))

    def close(*paths):
        for path in paths:
            client.send('textDocument/didClose', dict(textDocument=dict(uri=path.as_uri())))

    try:
        members = (entry, left, right, anchor) if disk_entry else (entry, left, right)
        initialize(client, entry, members, directory, background_workspace_symbols=False)
        if disk_entry:
            entry.write_bytes(entry_body.encode('utf8'))
            client.open(anchor, 'func editor_anchor() as int\n return 0\nend\n')
        else:
            client.open(entry, entry_body)
        client.open(left, disk, 5)
        client.open(right, disk, 6)
        check('initial', (5, 6), (disk, disk), False)
        close(left, right)
        check('both-on-disk', (None, None), (disk, disk), True)
        client.open(left, left_draft)
        client.open(right, right_draft)
        check('both-open-with-drafts', (1, 1), (left_draft, right_draft), True)
        close(left, right)
        client.open(left, left_draft)
        client.open(right, right_draft)
        check('both-identities-replaced', (1, 1), (left_draft, right_draft), True)
        close(right)
        check('left-open', (1, None), (left_draft, disk), True)
        close(left)
        client.open(right, right_draft)
        check('exchange', (None, 1), (disk, right_draft), True)
        close(right)
        client.open(left, changed)
        check('exchange-with-different-import', (1, None), (changed, disk), False)
        target = client.call('textDocument/definition', dict(textDocument=dict(uri=left.as_uri()),
                             version=1, position=position(changed, changed.index('selected()'))))
        assert target['uri'] == extra.as_uri(), target
        if disk_entry:
            close(left)
            entry_body = entry_body.replace('compute(3)', 'compute(7)')
            entry.write_bytes(entry_body.encode('utf8'))
            client.open(left, changed)
            check('disk-entry-rewritten', (1, None), (changed, disk), False)
        else:
            close(entry)
            client.open(entry, entry_body)
            check('entry-identity-replaced', (1, None), (changed, disk), False)
        return rows
    finally:
        assert not client.stop() and client.process.returncode == 0


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--server', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    server = args.server.resolve(strict=True)
    output = args.output.resolve()
    output.mkdir(parents=True, exist_ok=False)
    sha = lambda p: hashlib.sha256(Path(p).read_bytes()).hexdigest()
    protected = {str(server): sha(server), str(Path(__file__)): sha(__file__)}
    cases = []
    report = dict(status='failed', cases=cases, protected=protected, scope=__doc__)
    try:
        for opened in [False, True]:
            directory = output/('opened' if opened else 'disk')
            directory.mkdir()
            entry, left, right = [directory/p for p in ['main.xl', 'member_left.xl', 'member_right.xl']]
            entry_body = 'import member_left\nimport member_right\nfunc main(...) as int\n return member_left.compute(3)+member_right.compute(4)\nend\n'
            entry.write_bytes(entry_body.encode())
            protected[str(entry)] = sha(entry)
            client = AutomaticClient(server, directory/'absent/xl.exe', directory)
            def done(name, **details):
                cases.append(dict(name=('opened-' if opened else 'disk-')+name, passed=True, **details))
            try:
                initialize(client, entry, [entry, left, right], directory)
                if opened:
                    client.open(entry, entry_body, 1)
                bodies = [source(4, 0, False), source(4, 1, True)]
                client.open(left, bodies[0], 7)
                client.open(right, bodies[1], 7)
                result = checked(client, left, 7)
                assert result['ok'] and not result['count'] and result['entryOpen'] == opened and result['retainedEntry'], result
                previous = result['analysis']
                assert previous['semanticFunctionsChecked'] >= 13 and not previous['semanticFunctionsReused'], previous
                assert previous['workerThreadId'] != previous['captureThreadId'], previous
                done('initial-real-worker-and-semantic-capture', analysis=previous)
                for i in range(1, 5):
                    bodies = [source(4, i+d, bool((i+d) % 2)) for d in range(2)]
                    client.change(left, bodies[0], 7+i)
                    client.change(right, bodies[1], 7+i)
                    result = checked(client, left, 7+i)
                    assert result['ok'] and not result['count'] and result['semanticDefinitions'], result
                    current = result['analysis']
                    assert current['builds'] == i+1 and not current['cacheHits'], current
                    assert current['semanticContextHits'] == i and current['semanticFunctionsReused'] > previous['semanticFunctionsReused'], current
                    assert current['semanticFunctionsChecked'] > previous['semanticFunctionsChecked'], current
                    assert 0 < current['semanticMemoBytes'] <= 64*1024*1024, current
                    documents = {Path(d['path']): d for d in result['documents']}
                    assert documents[left]['version'] == documents[right]['version'] == 7+i, documents
                    assert documents[entry]['origin'] == ('overlay' if opened else 'disk'), documents
                    if not opened:
                        assert 'version' not in documents[entry], documents
                    start = bodies[1].index('func work_3(')
                    declaration = bodies[1].index('local =', start)
                    reference = bodies[1].index('return local', start) + len('return ')
                    definition = client.call('textDocument/definition', dict(textDocument=dict(uri=right.as_uri()),
                        version=7+i, position=position(bodies[1], reference)))
                    assert definition['uri'] == right.as_uri() and definition['range']['start'] == position(bodies[1], declaration), definition
                    previous = current
                done('four-two-member-body-edits-reuse-real-functions', analysis=current)
                done('current-versions-and-cross-file-relocated-navigation')
                repeated = checked(client, left, 11)
                assert repeated['analysis']['builds'] == 5 and repeated['analysis']['cacheHits'] == 1, repeated
                done('exact-hit-keeps-built-work-and-guards')
                client.change(left, 'export func compute(string value) as int\n return 0\nend\n', 12)
                failed = checked(client, left, 12)
                assert not failed['ok'] and failed['count'] and not failed['semanticDefinitions'], failed
                client.change(left, bodies[0], 13)
                repaired = checked(client, left, 13)
                assert repaired['ok'] and not repaired['count'], repaired
                done('signature-change-error-and-repair-use-original-checker')
                at=bodies[0].index(' if local > 0 then\r\n')
                local=bodies[0][:at]+' int inserted = local+1\r\n'+bodies[0][at:]
                client.change(left,local,14)
                inserted=checked(client,left,14)
                assert inserted['ok'] and inserted['analysis']['semanticFunctionsReused']-repaired['analysis']['semanticFunctionsReused']>=6,inserted
                done('member-local-insertion-rebinds-unchanged-function-facts',analysis=inserted['analysis'])
                client.change(left,bodies[0],15)
                repaired=checked(client,left,15)
                assert repaired['ok'] and repaired['analysis']['semanticFunctionsReused']-inserted['analysis']['semanticFunctionsReused']>=6,repaired
                done('member-local-removal-preserves-current-cross-member-facts',analysis=repaired['analysis'])
                trivia=bodies[0]+'// 新注释😀\r\n/* nested /* comment */ tail */\r\n'
                client.change(left,trivia,16)
                present=checked(client,left,16)
                work=present['analysis']['lastBuildModuleSyntax']
                document=next(d for d in present['documents'] if Path(d['path'])==left)
                assert present['ok'] and not present['count'] and document['version']==16,present
                assert not work['full'] and not work['fragments'] and work['reused']>=6,work
                start=trivia.index('func work_3(')
                declaration=trivia.index('local =',start)
                reference=trivia.index('return local',start)+len('return ')
                target=client.call('textDocument/definition',dict(textDocument=dict(uri=left.as_uri()),
                    version=16,position=position(trivia,reference)))
                assert target['uri']==left.as_uri() and target['range']['start']==position(trivia,declaration),target
                done('trailing-trivia-keeps-module-syntax-and-current-definition',work=work)
                before = present['analysis']['semanticContextHits']
                client.send('textDocument/didClose', dict(textDocument=dict(uri=left.as_uri())))
                client.open(left, bodies[0], 1)
                reopened = checked(client, left, 1)
                assert reopened['ok'] and reopened['analysis']['semanticContextHits'] == before, reopened
                done('reopened-member-identity-fences-memo-baseline')
                assert not left.exists() and not right.exists()
            finally:
                client.stop()
                assert client.process.returncode == 0
        cases.append(dict(name='mixed-member-edits-retain-fresh-native-forest', passed=True,
                          **check_mixed_member_edits(server, output/'mixed-member-edits')))
        cases.append(dict(name='member-lifecycle-revalidates-resolution-before-semantic-reuse', passed=True,
                          transitions=check_member_lifecycle(server,output/'member-lifecycle')))
        cases.append(dict(name='explicit-source-import-uses-the-current-editor-snapshot', passed=True,
                          transitions=check_explicit_source_import(server,output/'explicit-source-import')))
        cases.append(dict(name='explicit-source-reopen-retains-semantics-after-package-probe', passed=True,
                          transitions=check_member_lifecycle(server,output/'explicit-source-reopen',quoted=True)))
        cases.append(dict(name='batch-member-lifecycle-keeps-individual-source-proofs', passed=True,
                          transitions=check_batch_member_lifecycle(server,output/'batch-member-lifecycle')))
        cases.append(dict(name='disk-entry-retains-semantics-for-reopened-members', passed=True,
                          transitions=check_batch_member_lifecycle(server,output/'disk-entry-lifecycle',disk_entry=True)))
        assert len(cases) == 24 and all(sha(p) == h for p, h in protected.items())
        report['status'] = 'passed'
    finally:
        (output/'result.json').write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding='utf8')
    print(json.dumps(dict(status='passed', cases=len(cases), output=str(output)), ensure_ascii=False))


if __name__ == '__main__':
    main()
