"""Verify cursor-only call recovery against real unsaved LSP documents."""
import argparse
import hashlib
import json
from pathlib import Path

from check_language_definitions import position
from check_lsp_automatic_diagnostics import AutomaticClient
from check_lsp_type_definition import location


HEAD = ('func plus(int value) as int\n return value\nend\n'
        'func main(...) as int\n int zzLocal=7\n return ')
TAIL = '\nend\nfunc tail() as int\n return 2\nend\n'


def exercise(c, entry, dep, shared, cases):
    caps = {'textDocument': {'completion': {'completionList': {'itemDefaults': ['editRange']}}}}
    c.call('initialize', {'capabilities': caps if shared else {}, 'initializationOptions': {
        'automaticDiagnostics': False, 'checkOnSave': False, 'backgroundWorkspaceSymbols': False}})
    c.send('initialized', {})
    doc = {'uri': entry.as_uri()}
    version = 1
    source = HEAD + 'plus(z' + TAIL
    c.open(entry, source, version)

    def change(text):
        nonlocal source, version
        source = text
        version += 1
        c.change(entry, source, version)

    def edit(start, end, text):
        nonlocal source, version
        span = {'start': position(source, start), 'end': position(source, end)}
        version += 1
        c.send('textDocument/didChange', {'textDocument': {**doc, 'version': version},
               'contentChanges': [{'range': span, 'text': text}]})
        source = source[:start] + text + source[end:]

    def complete(at):
        result = c.call('textDocument/completion', {'textDocument': doc, 'version': version,
                                                     'position': position(source, at)})
        assert result['version'] == version and result['checkedCompilation'] is False, result
        return result

    def expect(token, prefix, label='zzLocal', declaration=None):
        start = source.rindex(token) if token else source.index(TAIL)
        value = complete(start + len(prefix))
        span = location(entry, source, token, start)['range']
        assert value['available'] and value['prefix'] == prefix, (source, value.get('error'))
        assert value['replacementRange'] == span, value
        item, = [v for v in value['items'] if v['label'] == label]
        assert item['data']['declaration'] == (declaration or location(entry, source, label)), item
        if shared:
            assert value['itemDefaults'] == {'editRange': span} and 'textEdit' not in item, value
        else:
            assert item['textEdit'] == {'range': span, 'newText': label}, item
        return value['items']

    def check(ok):
        result = c.call('xlang/check', {'textDocument': doc, 'version': version})
        assert result['ok'] is ok and (ok or result['phase'] == 'parse'), result
        assert bool(c.latest[entry.as_uri()]['diagnostics']) != ok, c.latest

    expect('z', 'z')
    check(False)
    at = source.index(TAIL)
    edit(at, at, 'zLocal')
    before = expect('zzLocal', 'zzL')
    check(False)
    at = source.index(TAIL)
    edit(at, at, ')')
    check(True)
    assert expect('zzLocal', 'zzL') == before
    edit(at, at + 1, '')
    assert expect('zzLocal', 'zzL') == before
    check(False)
    cases.append('incremental-prefix-real-close-and-reopen-preserve-diagnostics')

    for call in ('plus(zzL // )', 'plus(zzL /*(*/', 'plus(zzL; int k=1', 'plus(zzL\n int k=1',
                 'plus((zzL', 'plus(plus(zzL', 'plus(plus(zzL)', 'plus(plus(zzL\n )', 'plus(\n zzL'):
        change(HEAD + call + TAIL)
        expect('zzL', 'zzL')
        cases.append(call)
    change(HEAD.replace('plus(int value) as int', 'plus<T>(T value) as T') + 'plus::<int>(zzL' + TAIL)
    expect('zzL', 'zzL')
    cases.append('explicit-type-argument')
    change('\ufeff' + (HEAD.replace('zzLocal', '结果')
                       + 'plus(/* 😀 */ 结占位' + TAIL).replace('\n', '\r\n'))
    expect('结占位', '结', '结果')
    cases.append('bom-crlf-utf16-full-identifier-replacement')

    library = 'export class Box\n int value\nend\n'
    c.open(dep, library, 1)
    change('import dep\n' + HEAD.replace('int zzLocal=7', 'auto box=dep.Box()') + 'plus(box.' + TAIL)
    expect('', '', 'value', location(dep, library, 'value'))
    shifted = '\n' + library.replace('value', 'modified')
    c.change(dep, shifted, 2)
    rows = expect('', '', 'modified', location(dep, shifted, 'modified'))
    assert 'value' not in [item['label'] for item in rows]
    cases.append('empty-member-prefix-and-unsaved-import-invalidation')

    for call in ('(zzL', '1 > (zzL', '1 >> (zzL', 'plus(zzL]', 'plus(zzL /*', 'plus(zzL +',
                 'plus(zzL,', 'plus(zzL) + plus(', 'plus(zzL\n)\n plus(', 'plus(' * 257 + 'zzL'):
        change(HEAD + call + TAIL)
        response = complete(source.rindex('zzL') + 3)
        assert not response['available'] and not response['items'], (call, response['items'])
        cases.append('decline-' + call[:32])
    change(HEAD + 'plus(zzLocal)' + TAIL)
    check(True)
    expect('zzLocal', 'zzL')
    cases.append('normal-completion-after-declines')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--server', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    server = args.server.resolve(strict=True)
    out = args.output.resolve()
    root = out / '调用😀'
    root.mkdir(parents=True)
    entry, dep = root / '入口.xl', root / 'dep.xl'
    for path in (entry, dep):
        path.write_bytes(b'// overlay only\n')
    protected = {p: hashlib.sha256(p.read_bytes()).digest() for p in (entry, dep, server)}
    cases = {}
    report = {'status': 'failed', 'cases': cases}
    try:
        for mode in ('explicit', 'shared'):
            client = AutomaticClient(server, root / 'absent/xl.exe', root)
            cases[mode] = []
            try:
                exercise(client, entry, dep, mode == 'shared', cases[mode])
            finally:
                stderr = client.stop()
                (out / (mode + '.json')).write_text(json.dumps(client.transcript, indent=2), encoding='utf8')
                assert client.process.returncode == 0 and not stderr, stderr
        assert all(hashlib.sha256(p.read_bytes()).digest() == h for p, h in protected.items())
        report['status'] = 'passed'
    finally:
        (out / 'result.json').write_text(json.dumps(report, indent=2), encoding='utf8')
    print('PASS open-call completion', sum(map(len, cases.values())), 'scenarios')


if __name__ == '__main__':
    main()
