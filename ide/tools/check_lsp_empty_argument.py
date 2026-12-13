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


class CompletionDocument:
    """One unsaved document with versioned edits and checked completion ranges."""

    def __init__(self, client, entry, shared, source, *, kinds=None):
        self.client, self.entry, self.shared = client, entry, shared
        self.doc = {'uri': entry.as_uri()}
        self.source, self.version = source, 1
        caps = {'textDocument': {'completion': {'completionList': {'itemDefaults': ['editRange']}}}}
        if not shared:
            caps = {}
        if kinds is not None:
            caps.setdefault('textDocument', {}).setdefault('completion', {})['completionItemKind'] = {'valueSet': kinds}
        init = client.call('initialize', {'capabilities': caps, 'initializationOptions': {
            'automaticDiagnostics': False, 'checkOnSave': False, 'backgroundWorkspaceSymbols': False}})
        self.server_version = tuple(map(int, init['serverInfo']['version'].split('.')))
        client.send('initialized', {})
        client.open(entry, source, self.version)

    def change(self, text):
        self.source = text
        self.version += 1
        self.client.change(self.entry, text, self.version)

    def edit(self, start, end, text):
        span = {'start': position(self.source, start), 'end': position(self.source, end)}
        self.version += 1
        self.client.send('textDocument/didChange', {'textDocument': {**self.doc, 'version': self.version},
                         'contentChanges': [{'range': span, 'text': text}]})
        self.source = self.source[:start] + text + self.source[end:]

    def complete(self, at):
        result = self.client.call('textDocument/completion', {
            'textDocument': self.doc, 'version': self.version, 'position': position(self.source, at)})
        assert result['version'] == self.version and result['checkedCompilation'] is False, result
        return result

    def expect(self, at, label='zzLocal', suffix=''):
        value = self.complete(at)
        source = self.source
        if label is None:
            assert not value['available'] and not value['items'], (source, value['items'][:2])
            return
        point = position(source, at)
        span = {'start': point, 'end': position(source, at + len(suffix))}
        assert value['available'] and value['prefix'] == '', (source, value.get('error'))
        assert value['replacementRange'] == span, (source, value['replacementRange'], span)
        assert not any('__xl6_' in row['label'] for row in value['items'])
        item, = [row for row in value['items'] if row['label'] == label]
        assert item['data']['declaration'] == location(self.entry, source, label), item
        if self.shared:
            assert value['itemDefaults'] == {'editRange': span} and 'textEdit' not in item, value
        else:
            assert item['textEdit'] == {'range': span, 'newText': label}, item
        return item['label']

    def check(self, ok):
        result = self.client.call('xlang/check', {'textDocument': self.doc, 'version': self.version})
        assert result['ok'] is ok and bool(result['count']) != ok, result
        assert bool(self.client.latest[self.entry.as_uri()]['diagnostics']) != ok, self.client.latest


def exercise(c, entry, shared, cases):
    doc = CompletionDocument(c, entry, shared, HEAD + 'plus(' + TAIL)
    at = doc.source.index(TAIL)
    doc.expect(at)
    doc.check(False)
    doc.edit(at, at, ')')
    doc.expect(at)
    doc.check(False)
    doc.edit(at, at, '7, ')
    label = doc.expect(at + 3)
    doc.edit(at + 3, at + 3, label)
    assert doc.source == HEAD + 'plus(7, zzLocal)' + TAIL
    doc.check(True)
    doc.edit(at + 3, at + 3 + len(label), '')
    doc.expect(at + 3)
    doc.edit(at + 3, at + 4, '')
    doc.expect(at + 3)
    doc.check(False)
    cases.append('incremental-open-close-comma-insert-undo-and-reopen')

    for call in ('plus(|)', 'plus(  | )', 'plus( |, 7)', 'plus(7,|)', 'plus(7, |', 'plus(plus(1,2), |',
                 'plus(plus(|))', 'plus(plus(|', 'plus(\n |', 'plus(7,\r\n  |)', 'plus(| // )',
                 'plus(/* ) /* nested */ */ |)', 'plus(// , )\n |)', 'plus(/* , */|)', 'plus(| /* ) */)',
                 'plus(/* // */\n |)', 'plus("http://", // )\n |)', 'plus(// */\n |)',
                 'plus(7, |; int following=1', 'plus(7, |\n int following=1'):
        doc.change(HEAD + call.replace('|', '') + TAIL)
        doc.expect(len(HEAD) + call.index('|'))
        cases.append(call)
    doc.change(HEAD.replace('plus(int a,int b=1) as int', 'plus<T>(T a,T b) as T') + 'plus::<int>(7, )' + TAIL)
    doc.expect(doc.source.index(TAIL) - 1)
    cases.append('explicit-generic-call')
    doc.change('\ufeff' + (HEAD.replace('zzLocal', '结果') + 'plus(7, /* 😀 */ )' + TAIL).replace('\n', '\r\n'))
    doc.expect(doc.source.index('*/ )') + 3, '结果')
    cases.append('bom-crlf-non-bmp-gap')
    doc.change(HEAD + 'plus(zzOther)' + TAIL)
    doc.expect(doc.source.rindex('zzOther'), suffix='zzOther')
    cases.append('full-identifier-suffix')
    for call in ('(|)', '1 > (|)', '(7, |)', 'plus( | zzLocal)', 'plus(7 |)', 'plus(|1)', 'plus( |+7)',
                 'plus("x( |")', 'plus(// |', 'plus(/* | */)', 'plus(7, /* |', 'plus((|))', 'plus([7, | 8])',
                 'plus(' * 257 + '|'):
        doc.change(HEAD + call.replace('|', '') + TAIL)
        response = doc.complete(len(HEAD) + call.index('|'))
        assert not response['available'] and not response['items'], (call, response['items'])
        cases.append('decline-' + call[:32])
    doc.change('func declared( ) as int\n return 1\nend\n' + HEAD + 'plus(7)' + TAIL)
    response = doc.complete(doc.source.index('( )') + 1)
    assert not response['available'] and not response['items']
    cases.append('decline-parameter-declaration')
    doc.change(HEAD + 'plus(7, zzLocal)' + TAIL)
    doc.check(True)
    cases.append('unmodified-check-after-declines')


def run_completion_cases(exercise, name, description):
    parser = argparse.ArgumentParser(description=description)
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
    print(f'PASS {name} completion', sum(map(len, cases.values())), 'scenarios')


def main():
    run_completion_cases(exercise, 'empty-argument', __doc__)


if __name__ == '__main__':
    main()
