"""Exercise import navigation on rejected, changed and repaired editor input."""
import argparse
import hashlib
import json
from pathlib import Path
import time

from check_lsp_automatic_diagnostics import AutomaticClient
from check_lsp_document_link import DEFINITION, LIB, LINK, TAIL, reject
from check_lsp_type_definition import location, query


def exercise(client, root, proof, cases):
    entry, dep, other = root / '入口.xl', root / 'dep.xl', root / 'other.xl'
    params = {'textDocument': {'uri': entry.as_uri()}}
    caps = {'experimental': {'definitionInputProof': True}} if proof else {}
    init = client.call('initialize', {'capabilities': caps, 'initializationOptions': {
        'automaticDiagnostics': False, 'checkOnSave': False, 'backgroundWorkspaceSymbols': False}})
    assert 'documentLinkProvider' in init['capabilities']
    cached_miss = tuple(map(int, init['serverInfo']['version'].split('.'))) >= (0, 145)
    client.send('initialized', {})
    source = '\ufeffimport dep' + TAIL.replace('return 0', 'return dep.answer() + missing()')
    client.open(entry, source)
    client.open(dep, LIB)

    def checked(version, phase):
        result = client.call('xlang/check', {**params, 'version': version})
        assert result['phase'] == phase and result['ok'] == (phase == 'checked'), result
        assert result['semanticDefinitions'] == result['ok']
        assert bool(result['diagnostics']) != result['ok']
        return result

    def links(name, target, **extra):
        found = client.call(LINK, {**params, **extra})
        expected = [{'target': target.as_uri(), 'range': location(entry, source, name)['range']}] if target else []
        assert found == expected, (source, found, expected)

    def jump(name, target, overlay=None, **extra):
        value = client.call(DEFINITION, query(entry, source, name, 1, **extra))
        if target and proof:
            doc = value.pop('xlang')['document']
            assert doc.get('version') == overlay and doc['origin'] == ('overlay' if overlay else 'disk')
            if not overlay:
                assert doc['input']['rawSha256'] == hashlib.sha256(target.read_bytes()).hexdigest()
        assert value == (location(target, '', '', 0) if target else None), (name, value)

    jump('dep', dep, 1)
    links('dep', dep)
    first = checked(1, 'sem')
    bound = {'checkId': first['checkId'], 'version': 1}
    links('dep', dep, **bound)
    jump('dep', dep, 1, **bound)
    jump('answer', None)
    if cached_miss:
        # A new analysis would retire the check ID. A miss also has to
        # leave ordinary queries in other open documents available.
        jump('answer', None, **bound)
        links('dep', dep, **bound)
        cases.append('semantic-miss-retains-bound-imports')
    assert checked(1, 'sem')['diagnostics'] == first['diagnostics']
    cases.append('cold-and-bound-links-preserve-original-diagnostics')
    client.change(dep, '\n' + LIB, 2)
    reject(client, LINK, {**params, **bound}, -32801)
    jump('dep', dep, 2)
    cases.append('no-stale-overlay-target')
    source = 'import other' + TAIL.replace('return 0', 'return missing()')
    client.change(entry, source, 2)
    links('other', other)
    jump('other', other)
    checked(2, 'sem')
    cases.append('cold-links-after-retarget-to-disk')
    source = source.replace('import other', 'import absent')
    client.change(entry, source, 3)
    links('absent', None)
    jump('absent', None)
    checked(3, 'import')
    cases.append('do-not-reuse-prior-graph-after-resolution-failure')
    source = 'import dep' + TAIL.replace('return 0', 'return dep.answer()')
    client.change(entry, source, 4)
    checked(4, 'checked')
    links('dep', dep)
    member = client.call(DEFINITION, query(entry, source, 'answer'))
    assert member['range'] == location(dep, '\n' + LIB, 'answer')['range']
    cases.append('typed-member-restored')
    source = '\ufeffimport /* 中文😀 */ dep' + TAIL.replace('return 0', 'return 2 +')
    client.change(entry, source, 5)
    jump('dep', dep, 2)
    links('dep', dep)
    broken = checked(5, 'parse')
    bound = {'checkId': broken['checkId'], 'version': 5}
    links('dep', dep, **bound)
    jump('dep', dep, 2, **bound)
    jump('main', None, **bound)
    after = checked(5, 'parse')
    for key in ('diagnostics', 'documents', 'semanticDefinitions'):
        assert after[key] == broken[key], key
    cases.append('unfinished-body-cold-and-bound-overlay')
    source = 'from other import answer' + TAIL.replace('return 0', 'return 2 +')
    client.change(entry, source, 6)
    reject(client, LINK, {**params, **bound}, -32602)
    links('other', other)
    jump('other', other)
    jump('answer', None)
    checked(6, 'parse')
    cases.append('unfinished-body-retarget-to-disk')
    source = '// import dep\nfunc main(\n'
    client.change(entry, source, 7)
    links('dep', None)
    jump('dep', None)
    cases.append('no-header-no-links')
    source = 'import dep\nimport '
    client.change(entry, source, 8)
    links('dep', dep)
    client.change(dep, 'export func broken(\n', 3)
    jump('dep', None)
    links('dep', None)
    cases.append('incomplete-last-import-and-invalid-dependency')
    client.change(dep, LIB, 4)
    source = 'import dep' + TAIL.replace('return 0', 'return dep.answer()')
    client.change(entry, source, 9)
    checked(9, 'checked')
    member = client.call(DEFINITION, query(entry, source, 'answer'))
    assert member['range'] == location(dep, LIB, 'answer')['range']
    cases.append('typed-member-after-parse-repair')
    late = root / 'late.xl'
    source = 'import late' + TAIL.replace('return 0', 'return 2 +')
    client.change(entry, source, 10)
    links('late', None)

    def wait_for_links(expected):
        limit = time.monotonic() + 6
        while True:
            found = client.call(LINK, params)
            if bool(found) == expected:
                break
            assert time.monotonic() < limit, (source, expected, found)
            time.sleep(.1)

    try:
        with late.open('xb') as target:
            target.write(LIB.encode())
        wait_for_links(True)
        jump('late', late)
    finally:
        late.unlink(missing_ok=True)
    wait_for_links(False)
    jump('late', None)
    cases.append('missing-created-and-deleted-disk-target-without-edit')
    source = 'import dep' + TAIL.replace('return 0', 'return 2 +')
    client.change(entry, source, 11)
    bound = {'checkId': checked(11, 'parse')['checkId'], 'version': 11}
    first = client.request + 1
    client.request += 3
    client.batch([
        dict(jsonrpc='2.0', method=LINK, params={**params, **bound}, id=first),
        dict(jsonrpc='2.0', method=DEFINITION, params=query(entry, source, 'dep', 1, **bound), id=first + 1),
        dict(jsonrpc='2.0', method=LINK, params={**params, **bound}, id=first + 2),
        dict(jsonrpc='2.0', method='$/cancelRequest', params={'id': first}),
    ])
    responses = {}
    while len(responses) < 3:
        event = client.next()
        if 'id' in event:
            assert first <= event['id'] <= first + 2 and event['id'] not in responses, event
            responses[event['id']] = event
    expected = [{'target': dep.as_uri(), 'range': location(entry, source, 'dep')['range']}]
    # Cancellation can race with an already completed reply. It cannot
    # retire the header or the other requests waiting on the same check.
    cancelled = responses[first]
    assert cancelled.get('error', {}).get('code') == -32800 or cancelled.get('result') == expected, cancelled
    assert responses[first + 1]['result']['uri'] == dep.as_uri()
    assert responses[first + 2]['result'] == expected
    jump('dep', dep, 4, **bound)
    cases.append('concurrent-links-and-definition-share-header-across-cancel')
    if cached_miss:
        source = TAIL.replace('return 0', 'return missing()')
        client.change(entry, source, 12)
        bound = {'checkId': checked(12, 'sem')['checkId'], 'version': 12}
        jump('missing', None)
        jump('missing', None, **bound)
        links('missing', None, **bound)
        source = 'func missing() as int\n return 1\nend\n' + source
        client.change(entry, source, 13)
        actual = client.call(DEFINITION, query(entry, source, 'return missing', 8))
        assert actual['range'] == location(entry, source, 'missing')['range']
        cases.append('no-import-miss-expires-after-entry-edit')
        source = 'import dep' + TAIL.replace('return 0', 'return missing2()')
        client.change(entry, source, 14)
        jump('missing2', None)
        own = LIB + TAIL.replace('return 0', 'return answer()')
        client.change(dep, own, 5)
        checked(14, 'sem')
        actual = client.call(DEFINITION, query(dep, own, 'return answer', 8))
        assert actual['range'] == location(dep, own, 'answer')['range']
        cases.append('rejected-importer-does-not-mask-open-dependency')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--server', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    server = args.server.resolve(strict=True)
    out = args.output.resolve()
    root = out / '错误恢复 😀'
    root.mkdir(parents=True)
    for name, text in [('入口.xl', '// main\n'), ('dep.xl', '// overlay\n'), ('other.xl', '\ufeff' + LIB)]:
        (root / name).write_bytes(text.encode())
    protected = {p: hashlib.sha256(p.read_bytes()).digest() for p in [server, *root.glob('*.xl')]}
    report = {'status': 'failed', 'cases': {}}
    try:
        for mode in ('standard', 'proof'):
            client = AutomaticClient(server, root / 'absent/xl.exe', root)
            try:
                exercise(client, root, mode == 'proof', report['cases'].setdefault(mode, []))
            finally:
                stderr = client.stop()
                (out / (mode + '.json')).write_text(json.dumps(client.transcript, ensure_ascii=False), encoding='utf8')
                assert not client.process.returncode and not stderr, stderr
        assert all(hashlib.sha256(p.read_bytes()).digest() == h for p, h in protected.items())
        report['status'] = 'passed'
    finally:
        (out / 'result.json').write_text(json.dumps(report, indent=2), encoding='utf8')
    print('PASS import recovery', sum(map(len, report['cases'].values())), 'scenarios')


if __name__ == '__main__':
    main()
