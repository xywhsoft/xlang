"""Exercise import navigation on rejected, changed and repaired editor input."""
import argparse
import hashlib
import json
from pathlib import Path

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
