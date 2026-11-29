"""Validate native, versioned quick fixes through real stdio."""
import argparse
import hashlib
import json
from pathlib import Path

from check_language_definitions import position
from check_lsp_automatic_diagnostics import AutomaticClient
from check_lsp_formatting import utf16_offset


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--server', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    server = args.server.resolve(strict=True)
    output = args.output.resolve()
    output.mkdir(parents=True)
    path = output / '语法修复😀.xl'
    initial_disk = b'// leave the disk input alone\n'
    path.write_bytes(initial_disk)
    report = dict(status='failed', serverSha256=hashlib.sha256(server.read_bytes()).hexdigest(), cases=[])
    c = None
    version = 0
    source = ''

    def connect(*, versioned=True):
        client = AutomaticClient(server, output / 'absent-xl.exe', output)
        client.send('initialize', {
            'capabilities': {
                'textDocument': {'codeAction': {'codeActionLiteralSupport': {
                    'codeActionKind': {'valueSet': ['quickfix']},
                }}},
                'workspace': {'workspaceEdit': {'documentChanges': versioned}},
            },
            'initializationOptions': {'automaticDiagnostics': False, 'checkOnSave': False},
        }, 1)
        answer, _ = client.reply(1)
        assert answer['result']['capabilities'].get('codeActionProvider') == ({
            'codeActionKinds': ['quickfix'], 'resolveProvider': False,
        } if versioned else None), answer
        client.send('initialized', {})
        return client

    def set_source(text):
        nonlocal source, version
        version += 1
        if version == 1:
            c.open(path, text, version)
        else:
            c.change(path, text, version)
        source = text

    def params(at, **extra):
        caret = position(source, at)
        return dict(textDocument={'uri': path.as_uri()},
                    range={'start': caret, 'end': caret},
                    context={'diagnostics': [], 'only': ['quickfix'], 'triggerKind': 1},
                    **extra)

    def query(data):
        c.request += 1
        c.send('textDocument/codeAction', data, c.request)
        return c.reply(c.request)[0]

    def repaired(at, start, end, new_text, title):
        result = query(params(at))['result']
        assert result == [{
            'title': title,
            'kind': 'quickfix',
            'edit': {'documentChanges': [{
                'textDocument': {'uri': path.as_uri(), 'version': version},
                'edits': [{
                    'range': {'start': position(source, start), 'end': position(source, end)},
                    'newText': new_text,
                }],
            }]},
        }], result
        edit = result[0]['edit']['documentChanges'][0]['edits'][0]
        left, right = (utf16_offset(source, edit['range'][k]) for k in ('start', 'end'))
        updated = source[:left] + edit['newText'] + source[right:]
        set_source(updated)
        assert query(params(at))['result'] == []

    try:
        c = connect()
        for operator, word in (('&&', 'and'), ('||', 'or')):
            set_source(f'\ufefffunc main(...) as int\r\n string text = "😀"; bool flag = true{operator}false; return 0\r\nend')
            at = source.index(operator)
            repaired(at, at, at+len(operator), f' {word} ', f"Use '{word}' for '{operator}'")
            report['cases'].append(f'operator-{word}-with-bom-crlf-and-utf16')

        for eol, trailing in (('\n', True), ('\r\n', False), ('\r', False)):
            set_source('func main(...) as int' + eol + ' return 0' + (eol if trailing else ''))
            at = len(source)
            repaired(at, at, at, 'end' if trailing else eol + 'end', "Insert missing 'end'")
            report['cases'].append(f'missing-end-{eol.encode().hex()}-{trailing}')

        set_source('func main(...) as int\r\n return 0\r\nend\r\n/* alpha /* nested */ omega 😀')
        at = len(source)
        repaired(at, at, at, '\r\n*/', 'Close block comment')
        report['cases'].append('unclosed-block-comment-with-closed-nested-comment')

        set_source('func main(...) as int\n // && || !\n string text = "&& || !"; return 0\nend')
        assert query(params(source.index('&&')))['result'] == []
        set_source('func main(...) as int\n bool flag = true&&false; return 0')
        assert query(params(source.index('&&')))['result'] == []
        report['cases'].append('comments-strings-and-unproven-repairs-are-ignored')

        set_source('func main(...) as int\n string text = "😀"; bool flag = true&&false\n return 0\nend')
        at = source.index('&&')
        assert query(params(0))['result'] == []
        request = params(at)
        request['context']['only'] = ['refactor']
        assert query(request)['result'] == []
        request['context']['only'] = [23]
        assert query(request)['error']['code'] == -32602
        assert query(params(at, version=version-1))['error']['code'] == -32801
        request = params(at)
        cut = position(source, source.index('😀'))
        cut['character'] += 1
        request['range'] = {'start': cut, 'end': cut}
        assert query(request)['error']['code'] == -32602
        report['cases'].append('bounds-kind-filter-and-stale-version')

        before = c.call('xlang/analysisStats')
        assert query(params(source.index('string')))['result'] == []
        discovery = c.call('xlang/analysisStats')
        assert discovery['quickFixScans'] == before['quickFixScans']+1
        assert discovery['quickFixProofs'] == before['quickFixProofs']
        proof = query(params(at))['result']
        assert proof and query(params(at+1))['result'] == proof
        assert query(params(source.index('string')))['result'] == []
        after = c.call('xlang/analysisStats')
        assert after['workerThreadId'] != after['ownerThreadId']
        assert after['parses'] == before['parses'] and after['cacheHits'] > before['cacheHits']
        assert after['quickFixScans'] == discovery['quickFixScans']
        assert after['quickFixProofs'] == discovery['quickFixProofs']+1
        assert after['quickFixHits'] == discovery['quickFixHits']+1
        report['cases'].append('off-owner-scan-and-proof-reused-across-different-ranges')

        set_source(source)
        new_report = query(params(at+1))['result'][0]
        assert new_report['edit']['documentChanges'][0]['textDocument']['version'] == version
        unchanged = c.call('xlang/analysisStats')
        assert unchanged['quickFixScans'] == after['quickFixScans']
        assert unchanged['quickFixProofs'] == after['quickFixProofs']
        assert unchanged['quickFixHits'] == after['quickFixHits']+1
        report['cases'].append('same-bytes-new-version-reuses-proof-with-current-wire-version')

        second = output / 'other.xl'
        other = source.replace('&&', '||')
        c.open(second, other, 1)
        request = params(at)
        request['textDocument']['uri'] = second.as_uri()
        assert query(request)['result'][0]['title'] == "Use 'or' for '||'"
        assert query(params(at+1))['result'][0]['title'] == "Use 'and' for '&&'"
        separate = c.call('xlang/analysisStats')
        assert separate['quickFixProofs'] == unchanged['quickFixProofs']+1
        assert separate['quickFixHits'] == unchanged['quickFixHits']+1
        set_source(other)
        assert query(params(at))['result'][0]['title'] == "Use 'or' for '||'"
        changed = c.call('xlang/analysisStats')
        assert changed['quickFixProofs'] == separate['quickFixProofs']+1
        c.send('textDocument/didClose', {'textDocument': {'uri': path.as_uri()}})
        version = 0
        set_source(other)
        assert query(params(at))['result'][0]['edit']['documentChanges'][0]['textDocument']['version'] == 1
        reopened = c.call('xlang/analysisStats')
        assert reopened['quickFixProofs'] == changed['quickFixProofs']+1
        report['cases'].append('resident-document-isolation-and-invalidation-on-edit-and-reopen')

        # Use fresh syntax so the worker has real work between dispatch and cancellation.
        # A cached quick fix may finish before the owner reads the next frame.
        declarations = ''.join(f'func pending_{n}() as int\n return {n}\nend\n' for n in range(4096))
        set_source(other + '\n' + declarations)
        c.request += 1
        request_id = c.request
        c.batch([
            dict(jsonrpc='2.0', method='textDocument/codeAction', params=params(at), id=request_id),
            dict(jsonrpc='2.0', method='$/cancelRequest', params={'id': request_id}),
        ])
        reply, _ = c.reply(request_id)
        assert reply.get('error', {}).get('code') == -32800, reply
        set_source(other + '\n' + declarations.replace('pending_', 'stale_'))
        c.request += 1
        request_id = c.request
        c.batch([
            dict(jsonrpc='2.0', method='textDocument/codeAction', params=params(at), id=request_id),
            dict(jsonrpc='2.0', method='textDocument/didChange', params={
                'textDocument': {'uri': path.as_uri(), 'version': version+1},
                'contentChanges': [{'range': {'start': position(source, at), 'end': position(source, at+2)},
                                    'text': ' or '}],
            }),
        ])
        reply, _ = c.reply(request_id)
        assert reply.get('error', {}).get('code') == -32801, reply
        c.stop()
        assert c.process.returncode == 0
        report['cases'].append('in-flight-cancel-and-source-change')
        (output/'stdio.json').write_text(json.dumps(c.transcript,ensure_ascii=False),encoding='utf8')

        c = connect(versioned=False)
        assert query(params(at))['error']['code'] == -32601
        report['cases'].append('legacy-client-without-versioned-edits')
        assert path.read_bytes() == initial_disk
        report['status'] = 'passed'
    finally:
        if c:
            c.stop()
            name = 'legacy-stdio.json' if (output/'stdio.json').exists() else 'stdio.json'
            (output/name).write_text(json.dumps(c.transcript,ensure_ascii=False),encoding='utf8')
        (output/'result.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf8')
    print(f"PASS {len(report['cases'])} native quick-fix scenarios")


if __name__ == '__main__':
    main()
