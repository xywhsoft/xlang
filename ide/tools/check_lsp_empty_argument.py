"""Verify insertion-only completion at blank argument positions over stdio."""
import argparse
import hashlib
import json
from pathlib import Path

from check_language_definitions import position
from check_lsp_automatic_diagnostics import AutomaticClient
from check_lsp_type_definition import location


HEAD = ('func plus(int a,int b=1) as int\n return a+b\nend\n'
        'func main(...) as int\n int zzLocal=7\n return ')
TAIL = '\nend\nfunc tail() as int\n return 2\nend\n'


def exercise(c, entry, shared, cases):
    caps = {'textDocument': {'completion': {'completionList': {'itemDefaults': ['editRange']}}}}
    c.call('initialize', {'capabilities': caps if shared else {}, 'initializationOptions': {
        'automaticDiagnostics': False, 'checkOnSave': False, 'backgroundWorkspaceSymbols': False}})
    c.send('initialized', {})
    doc = {'uri': entry.as_uri()}
    version = 1
    source = HEAD + 'plus(' + TAIL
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

    def expect(at, label='zzLocal', suffix=''):
        value = complete(at)
        point = position(source, at)
        span = {'start': point, 'end': position(source, at + len(suffix))}
        assert value['available'] and value['prefix'] == '', (source, value.get('error'))
        assert value['replacementRange'] == span, (source, value['replacementRange'], span)
        assert not any('__xl6_' in row['label'] for row in value['items'])
        item, = [row for row in value['items'] if row['label'] == label]
        assert item['data']['declaration'] == location(entry, source, label), item
        if shared:
            assert value['itemDefaults'] == {'editRange': span} and 'textEdit' not in item, value
        else:
            assert item['textEdit'] == {'range': span, 'newText': label}, item
        return item['label']

    def check(ok):
        result = c.call('xlang/check', {'textDocument': doc, 'version': version})
        assert result['ok'] is ok, result
        assert bool(c.latest[entry.as_uri()]['diagnostics']) != ok, c.latest

    at = source.index(TAIL)
    expect(at)
    check(False)
    edit(at, at, ')')
    expect(at)
    check(False)
    edit(at, at, '7, ')
    label = expect(at + 3)
    edit(at + 3, at + 3, label)
    assert source == HEAD + 'plus(7, zzLocal)' + TAIL
    check(True)
    edit(at + 3, at + 3 + len(label), '')
    expect(at + 3)
    edit(at + 3, at + 4, '')
    expect(at + 3)
    check(False)
    cases.append('incremental-open-close-comma-insert-undo-and-reopen')

    for call in ('plus(|)', 'plus(  | )', 'plus( |, 7)', 'plus(7,|)', 'plus(7, |', 'plus(plus(1,2), |',
                 'plus(plus(|))', 'plus(plus(|', 'plus(\n |', 'plus(7,\r\n  |)', 'plus(| // )',
                 'plus(/* ) /* nested */ */ |)', 'plus(// , )\n |)', 'plus(/* , */|)', 'plus(| /* ) */)',
                 'plus(/* // */\n |)', 'plus("http://", // )\n |)', 'plus(// */\n |)',
                 'plus(7, |; int following=1', 'plus(7, |\n int following=1'):
        change(HEAD + call.replace('|', '') + TAIL)
        expect(len(HEAD) + call.index('|'))
        cases.append(call)
    change(HEAD.replace('plus(int a,int b=1) as int', 'plus<T>(T a,T b) as T') + 'plus::<int>(7, )' + TAIL)
    expect(source.index(TAIL) - 1)
    cases.append('explicit-generic-call')
    change('\ufeff' + (HEAD.replace('zzLocal', '结果') + 'plus(7, /* 😀 */ )' + TAIL).replace('\n', '\r\n'))
    expect(source.index('*/ )') + 3, '结果')
    cases.append('bom-crlf-non-bmp-gap')
    change(HEAD + 'plus(zzOther)' + TAIL)
    expect(source.rindex('zzOther'), suffix='zzOther')
    cases.append('full-identifier-suffix')
    for call in ('(|)', '1 > (|)', '(7, |)', 'plus( | zzLocal)', 'plus(7 |)', 'plus(|1)', 'plus( |+7)',
                 'plus("x( |")', 'plus(// |', 'plus(/* | */)', 'plus(7, /* |', 'plus((|))', 'plus([7, |])',
                 'plus(' * 257 + '|'):
        change(HEAD + call.replace('|', '') + TAIL)
        response = complete(len(HEAD) + call.index('|'))
        assert not response['available'] and not response['items'], (call, response['items'])
        cases.append('decline-' + call[:32])
    change('func declared( ) as int\n return 1\nend\n' + HEAD + 'plus(7)' + TAIL)
    response = complete(source.index('( )') + 1)
    assert not response['available'] and not response['items']
    cases.append('decline-parameter-declaration')
    change(HEAD + 'plus(7, zzLocal)' + TAIL)
    check(True)
    cases.append('unmodified-check-after-declines')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--server', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    server = args.server.resolve(strict=True)
    out = args.output.resolve()
    root = out / '调用😀'
    root.mkdir(parents=True)
    entry = root / '入口.xl'
    entry.write_bytes(b'// overlay only\n')
    protected = {p: hashlib.sha256(p.read_bytes()).digest() for p in (entry, server)}
    cases = {}
    report = {'status': 'failed', 'cases': cases}
    try:
        for mode in ('explicit', 'shared'):
            client = AutomaticClient(server, root / 'absent/xl.exe', root)
            cases[mode] = []
            try:
                exercise(client, entry, mode == 'shared', cases[mode])
            finally:
                stderr = client.stop()
                (out / (mode + '.json')).write_text(json.dumps(client.transcript, indent=2), encoding='utf8')
                assert client.process.returncode == 0 and not stderr, stderr
        assert all(hashlib.sha256(p.read_bytes()).digest() == h for p, h in protected.items())
        report['status'] = 'passed'
    finally:
        (out / 'result.json').write_text(json.dumps(report, indent=2), encoding='utf8')
    print('PASS empty-argument completion', sum(map(len, cases.values())), 'scenarios')


if __name__ == '__main__':
    main()
