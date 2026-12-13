"""Verify compiler-resolved import links and F12 with disk and editor inputs."""
import argparse
import hashlib
import json
from pathlib import Path

from check_language_definitions import position
from check_lsp_automatic_diagnostics import AutomaticClient
from check_lsp_type_definition import location, query


LINK = 'textDocument/documentLink'
DEFINITION = 'textDocument/definition'
TAIL = '\r\nfunc main(...) as int\r\n return 0\r\nend\r\n'
LIB = 'export func answer() as int\n return 7\nend\n'


def reject(client, method, params, code):
    client.request += 1
    client.send(method, params, client.request)
    reply, _ = client.reply(client.request)
    assert reply['error']['code'] == code, reply


def exercise(c, root, mode, cases):
    entry, dep, sub = root / '入口.xl', root / 'dep.xl', root / 'sub/dep.xl'
    params = {'textDocument': {'uri': entry.as_uri()}}
    proof = mode == 'proof'
    opts = dict(automaticDiagnostics=False, checkOnSave=False, backgroundWorkspaceSymbols=False)
    if mode == 'cli':
        opts['diagnosticsBackend'] = 'cli'
    caps = {'experimental': {'definitionInputProof': True}} if proof else {}
    reply = c.call('initialize', {'capabilities': caps, 'initializationOptions': opts})
    c.send('initialized', {})
    if mode == 'cli':
        assert 'documentLinkProvider' not in reply['capabilities']
        reject(c, LINK, params, -32601)
        cases.append('cli-not-advertised')
        return
    provider = reply['capabilities']['documentLinkProvider']
    assert isinstance(provider, dict) and not provider.get('resolveProvider')
    reject(c, LINK, params, -32602)
    source = '\ufeffimport dep as d\r\n// import dep\r\nimport "资料😀.xl"\r\nimport dep' + TAIL
    c.open(entry, source)
    c.open(dep, 'import leaf\n' + LIB)

    def link(needle, target, start=0):
        at = source.index(needle, start)
        return {'range': {'start': position(source, at), 'end': position(source, at + len(needle))},
                'target': target.as_uri()}

    def expect(expected, extra=None):
        result = c.call(LINK, {**params, **(extra or {})})
        assert result == expected, (source, result, expected)

    def jump(needle, target, offset=0, version=None):
        value = c.call(DEFINITION, query(entry, source, needle, offset))
        if proof and target:
            extra = value.pop('xlang')
            doc = extra['document']
            assert extra['schema'] == 1 and doc.get('version') == version, extra
            assert doc['origin'] == ('overlay' if version else 'disk') and 'normalizedSha256' in doc
            if not version:
                assert doc['input']['rawSha256'] == hashlib.sha256(target.read_bytes()).hexdigest()
        assert value == (location(target, '', '', 0) if target else None), (needle, value, target)

    expected = [link('dep', dep), link('"资料😀.xl"', root / '资料😀.xl'), link('dep', dep, source.rindex('dep'))]
    expect(expected)
    jump('dep', dep, 1, 1)
    jump('资料', root / '资料😀.xl')
    jump('// import dep', None, 11)
    jump('import dep', None, 2)
    jump('dep as', None, 3)
    cases.append('utf16-bom-crlf-quoted-repeated-aliased-comment-boundaries')
    batch = c.call('xlang/check', {**params, 'version': 1})
    assert batch['ok'], batch
    bound = {'version': 1, 'checkId': batch['checkId']}
    expect(expected, bound)
    reject(c, LINK, {**params, 'version': 0}, -32602)
    c.change(dep, '\n' + LIB, 2)
    reject(c, LINK, {**params, **bound}, -32801)
    jump('dep', dep, 0, 2)
    expect(expected)
    cases.append('bound-and-stale-snapshot-overlay-version')
    source = 'from /* dep /* nested */ */ dep import answer as a' + TAIL
    c.change(entry, source, 2)
    expect([link('dep', dep, source.rindex('dep'))])
    jump('dep import', dep, 2, 2)
    jump('dep /*', None, 1)
    cases.append('selective-nested-comment')
    for v, name in enumerate(('sub.dep', 'sub . dep', '"sub/dep.xl"', '"sub/../dep.xl"'), 3):
        source = 'import ' + name + TAIL
        target = dep if '..' in name else sub
        c.change(entry, source, v)
        expect([link(name, target)])
        jump(name, target, 2, 2 if target == dep else None)
    cases.append('same-basename-dotted-relative-quoted')
    first = position(source, source.index('"'))
    last = position(source, source.rindex('"') + 1)
    c.send('textDocument/didChange', {'textDocument': {'uri': entry.as_uri(), 'version': 7},
           'contentChanges': [{'range': {'start': first, 'end': last}, 'text': 'sub.dep'}]})
    source = 'import sub.dep' + TAIL
    expect([link('sub.dep', sub)])
    jump('sub.dep', sub, 5)
    source = 'import absent' + TAIL
    c.change(entry, source, 8)
    expect([])
    jump('absent', None)
    source = 'import dep' + TAIL.replace('return 0', 'string s = "import leaf"; return dep.answer()')
    c.change(entry, source, 9)
    expect([link('dep', dep)])
    jump('leaf', None)
    member = c.call(DEFINITION, query(entry, source, 'answer()'))
    assert member['uri'] == dep.as_uri() and member['range'] == location(dep, '\n' + LIB, 'answer')['range']
    cases.append('range-edit-missing-target-recovery-member-definition')
    c.send('textDocument/didClose', params)
    reject(c, LINK, params, -32602)
    c.open(entry, 'func main(...) as int\n return 0\nend\n')
    expect([])
    cases.append('reopen-without-imports')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--server', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    server = args.server.resolve(strict=True)
    out = args.output.resolve()
    root = out / '模块 😀'
    (root / 'sub').mkdir(parents=True)
    files = {'入口.xl': '// editor\n', 'dep.xl': '// overridden\n', 'leaf.xl': LIB,
             'sub/dep.xl': '\ufeff' + LIB.replace('\n', '\r\n'), '资料😀.xl': LIB}
    for name, text in files.items():
        (root / name).write_bytes(text.encode())
    protected = {p: hashlib.sha256(p.read_bytes()).digest() for p in [server, *(root / n for n in files)]}
    report = {'status': 'failed', 'cases': {}}
    try:
        for mode in ('standard', 'proof', 'cli'):
            client = AutomaticClient(server, root / 'absent/xl.exe', root)
            try:
                exercise(client, root, mode, report['cases'].setdefault(mode, []))
            finally:
                stderr = client.stop()
                (out / (mode + '.json')).write_text(json.dumps(client.transcript, ensure_ascii=False), encoding='utf8')
                assert client.process.returncode == 0 and not stderr, stderr
        assert all(hashlib.sha256(p.read_bytes()).digest() == h for p, h in protected.items())
        report['status'] = 'passed'
    finally:
        (out / 'result.json').write_text(json.dumps(report, indent=2), encoding='utf8')
    print('PASS import navigation', sum(map(len, report['cases'].values())), 'scenarios')


if __name__ == '__main__':
    main()
