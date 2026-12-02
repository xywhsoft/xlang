"""Exercise range-scoped inferred type hints on real stdio snapshots."""
import argparse
import hashlib
import json
from pathlib import Path

from check_language_definitions import position
from check_lsp_automatic_diagnostics import AutomaticClient


METHOD = 'textDocument/inlayHint'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--server', required=True, type=Path)
    parser.add_argument('--output', required=True, type=Path)
    args = parser.parse_args()
    server, out = args.server.resolve(strict=True), args.output.resolve()
    out.mkdir()
    path = out / '推断类型😀.xl'
    path.write_bytes(b'// disk differs from the editor overlay\n')
    client = AutomaticClient(server, out / 'absent/xl.exe', out)
    cases = []
    digest = hashlib.sha256(server.read_bytes()).hexdigest()
    source = (
        '\ufeffauto 总量 = 7\r\n'
        'func main(...) as int\r\n'
        ' string 文本 = "😀"; auto 局部 = 5\r\n'
        ' int 显式 = 6\r\n'
        ' return 总量\r\n'
        'end\r\n'
    )

    def params(text, start=0, end=None, **extra):
        return dict(textDocument=dict(uri=path.as_uri()),
                    range=dict(start=position(text, start), end=position(text, len(text) if end is None else end)),
                    **extra)

    def check(text, *bounds, **extra):
        return client.call(METHOD, params(text, *bounds, **extra))

    def fail(parameters, code):
        client.request += 1
        client.send(METHOD, parameters, client.request)
        reply, _ = client.reply(client.request)
        assert reply.get('error', {}).get('code') == code, reply

    def hint(text, name, type_name):
        return dict(position=position(text, text.index(name) + len(name)), label=': ' + type_name, kind=1)

    status = 'failed'
    try:
        client.send('initialize', dict(capabilities=dict(textDocument=dict(inlayHint={})),
                                       initializationOptions=dict(automaticDiagnostics=False, checkOnSave=False,
                                                                  backgroundWorkspaceSymbols=False)), 1)
        reply, _ = client.reply(1)
        capabilities = reply['result']['capabilities']
        assert capabilities['inlayHintProvider'] == {} and 'semanticTokensProvider' not in capabilities
        client.send('initialized', {})
        client.open(path, source, 1)
        end = source.index('局部') + len('局部')
        first = hint(source, '总量', 'int')
        second = hint(source, '局部', 'int')
        assert (actual := check(source)) == [first, second], actual
        cases.append('native types with BOM, CRLF, CJK, and a same-line supplementary character')
        assert check(source, end, end + 1) == [second]
        assert check(source, 0, end) == [first]
        assert check(source, end, end) == []
        cases.append('range boundaries and empty viewport')

        malformed = params(source)
        malformed['range']['start'] = position(source, source.index('😀'))
        malformed['range']['start']['character'] += 1
        fail(malformed, -32602)
        fail(params(source, len(source), 0), -32602)
        fail(params(source, version=0), -32602)
        fail(dict(textDocument=dict(uri=path.as_uri())), -32602)
        cases.append('malformed or stale requests are rejected')

        edited = source.replace('auto 局部 = 5', 'auto 局部 = "五"')
        client.change(path, edited, 2)
        assert (actual := check(edited)) == [first, hint(edited, '局部', 'string')], actual
        assert check(edited) == actual
        cases.append('unsaved edits replace inferred types and repeated queries agree')

        broken = edited.replace('return 总量', 'return 未声明')
        client.change(path, broken, 3)
        assert check(broken) is None
        cases.append('rejected analysis never returns prior hints')

        client.change(path, edited, 4)
        assert check(edited) == actual
        client.send('textDocument/didClose', dict(textDocument=dict(uri=path.as_uri())))
        fail(params(edited), -32602)
        client.open(path, source, 1)
        assert check(source) == [first, second]
        cases.append('recovery and close/reopen bind the current snapshot')

        dep = out / 'dep.xl'
        dep.write_text('auto 不应出现 = 3\nexport func get() as int\n return 不应出现\nend\n', encoding='utf-8')
        imported = 'import dep\n' + source.removeprefix('\ufeff')
        client.change(path, imported, 2)
        assert (actual := check(imported)) == [hint(imported, '总量', 'int'), hint(imported, '局部', 'int')], actual
        cases.append('a range never leaks hints from imported sources')

        segmented = '\ufeff// prefix\r\n' + ''.join(
            f'func helper{i}() as int\r\n auto 名称{i:02} = {i}\r\n return 名称{i:02}\r\nend\r\n'
            for i in range(24)
        )
        for version, text in enumerate((segmented, segmented.replace('// prefix', '// prefix 😀')), 3):
            client.change(path, text, version)
            expected = [hint(text, f'名称{i:02}', 'int') for i in range(24)]
            assert check(text) == expected
            for index in (0, 11, 23):
                anchor = text.index(f'名称{index:02}') + len('名称00')
                assert check(text, anchor, anchor + 1) == [expected[index]]
            assert check(text, 0, text.index('\r\n')) == []
        cases.append('viewport boundaries in distinct functions before and after a BOM-preserving byte shift')

        top_level = 'auto 顶层 = 8\r\n'
        client.change(path, top_level, 5)
        assert check(top_level) == [hint(top_level, '顶层', 'int')]
        cases.append('a module without function segments uses the same hint projection')
        assert path.read_bytes() == b'// disk differs from the editor overlay\n'
        status = 'passed'
    finally:
        stderr = client.stop()
        assert client.process.returncode == 0, stderr
        assert hashlib.sha256(server.read_bytes()).hexdigest() == digest
        (out / 'result.json').write_text(json.dumps(
            dict(status=status, serverSha256=digest, cases=cases, transcript=client.transcript),
            ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
    print(f'PASS inlay hints over stdio ({len(cases)} cases)', flush=True)


if __name__ == '__main__':
    main()
