"""Exercise formatting through stdio with exact UTF-16 edit application."""

import argparse
import hashlib
import json
from pathlib import Path
import re

from check_language_snapshots import Client


SOURCE = '''\ufeff#doc
  文档 😀\x20\x20
#end
  func sample(int value) as int
if value == 0 then
return value\x20\x20
    elseif value == 1 then
return 2
    else
try
string text = """甲😀
   字符串\x20\x20
 """
/* comment
   保持原样\x20\x20
*/
return value
catch error
return 0
finally
print("done")
end
end
  end'''

EXPECTED = '''\ufeff#doc
  文档 😀\x20\x20
#end
func sample(int value) as int
    if value == 0 then
        return value
    elseif value == 1 then
        return 2
    else
        try
            string text = """甲😀
   字符串\x20\x20
 """
/* comment
   保持原样\x20\x20
*/
            return value
        catch error
            return 0
        finally
            print("done")
        end
    end
end
'''


def utf16_offset(text, position):
    lines = list(re.finditer(r'[^\r\n]*(?:\r\n|\r|\n|$)', text))
    match = lines[position['line']]
    units = position['character']
    line = match[0].rstrip('\r\n')
    encoded = line.encode('utf-16-le')
    assert units * 2 <= len(encoded), position
    return match.start() + len(encoded[:units * 2].decode('utf-16-le'))


def apply_edits(text, edits):
    last = len(text)
    updated = text
    for edit in reversed(edits):
        start = utf16_offset(text, edit['range']['start'])
        end = utf16_offset(text, edit['range']['end'])
        assert start <= end <= last, edits
        assert all(c in ' \t\r\n' for c in text[start:end] + edit['newText']), edit
        updated = updated[:start] + edit['newText'] + updated[end:]
        last = start
    return updated


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('server', 'output'):
        parser.add_argument('--' + name, type=Path, required=True)
    args = parser.parse_args()
    server, out = args.server.resolve(strict=True), args.output.resolve()
    out.mkdir(parents=True)
    path = out / '格式化😀.xl'
    disk = b'// unsaved test input must not change this original file\n'
    path.write_bytes(disk)
    client = Client(server, out / 'absent-xl.exe', out)
    cases = []
    report = {'status': 'failed', 'cases': cases, 'serverSha256': hashlib.sha256(server.read_bytes()).hexdigest()}
    sequence = 1
    version = 1
    options = {'tabSize': 4, 'insertSpaces': True, 'trimTrailingWhitespace': True,
               'insertFinalNewline': True, 'trimFinalNewlines': True}

    def request(method='formatting', **overrides):
        nonlocal sequence
        sequence += 1
        params = {'textDocument': {'uri': path.as_uri()}, 'options': options, **overrides}
        client.send('textDocument/' + method, params, sequence)
        result, _ = client.reply(sequence)
        return result

    def change(text):
        nonlocal version
        version += 1
        client.change(path, text, version)

    def stats():
        nonlocal sequence
        sequence += 1
        client.send('xlang/analysisStats', {}, sequence)
        response, _ = client.reply(sequence)
        return response['result']

    try:
        client.initialize()
        capabilities = next(x['receive']['result']['capabilities'] for x in client.transcript
                            if x.get('receive', {}).get('id') == 1)
        assert capabilities['documentFormattingProvider'] and capabilities['documentRangeFormattingProvider']

        src = SOURCE.replace('\n', '\r\n')
        want = EXPECTED.replace('\n', '\r\n')
        client.open(path, src)
        edits = request()['result']
        got = apply_edits(src, edits)
        if got != want:
            (out / 'actual.xl').write_bytes(got.encode('utf8'))
            (out / 'expected.xl').write_bytes(want.encode('utf8'))
        assert got == want, edits
        cases.append('nested-blocks-bom-crlf-protected-multiline-and-final-newline')

        first = stats()
        assert first['workerThreadId'] and first['workerThreadId'] != first['ownerThreadId']
        assert request()['result'] == edits
        repeated = stats()
        assert repeated['parses'] == first['parses'] and repeated['cacheHits'] > first['cacheHits']
        cases.append('request-reuses-retained-syntax-off-protocol-thread')
        change(got)
        assert request()['result'] == []
        cases.append('idempotent-after-applying-edits')

        src = 'func sample() as int\nreturn 7\nend\n\n\n'
        change(src)
        edits = request(options={**options, 'insertSpaces': False})['result']
        assert apply_edits(src, edits) == 'func sample() as int\n\treturn 7\nend\n'
        cases.append('tabs-trim-final-newlines')

        src = 'func sample() as int\nif true then\nreturn 7\nend\nreturn 8\nend\n'
        change(src)
        selection = {'start': {'line': 2, 'character': 0}, 'end': {'line': 3, 'character': 0}}
        edits = request('rangeFormatting', range=selection)['result']
        assert apply_edits(src, edits) == src.replace('return 7', '        return 7')
        assert request('rangeFormatting', range={'start': selection['start'], 'end': selection['start']})['result'] == []
        cases.append('range-stays-inside-selection')

        src = 'func sample() as int\nstring text = "😀"  \nreturn 0\nend\n'
        change(src)
        split = {'line': 1, 'character': len('string text = "') + 1}
        assert request('rangeFormatting', range={'start': split, 'end': split})['error']['code'] == -32602
        assert request(options={'tabSize': 0, 'insertSpaces': True})['error']['code'] == -32602
        assert request(options={'tabSize': 4, 'insertSpaces': 'yes'})['error']['code'] == -32602
        assert request(version=version-1)['error']['code'] == -32801
        edits = request()['result']
        assert apply_edits(src, edits) == 'func sample() as int\n    string text = "😀"\n    return 0\nend\n'
        cases.append('utf16-trailing-whitespace-and-invalid-parameters')

        src = ('#doc\nExample\n#end\n class Sample\n func sample(int value) as int\n'
               'match value\ncase 0\nreturn 1\nelse\nprint(\n  "across lines"\n     )\n'
               'return value\nend\nend\n end\n')
        expected = ('#doc\nExample\n#end\nclass Sample\n    func sample(int value) as int\n'
                    '        match value\n            case 0\n                return 1\n'
                    '            else\n                print(\n  "across lines"\n     )\n'
                    '                return value\n        end\n    end\nend\n')
        change(src)
        assert apply_edits(src, request()['result']) == expected
        change(expected)
        assert request()['result'] == []
        cases.append('class-match-and-multiline-continuation')

        change('func sample() as int\n' + 'print(1)\n' * 8193 + 'return 0\nend\n')
        reply = request()
        assert reply['error']['code'] == -32603 and 'result' not in reply, reply.get('error')
        src = 'func sample() as int\nreturn 0\nend\n'
        change(src)
        assert apply_edits(src, request()['result']) == 'func sample() as int\n    return 0\nend\n'
        cases.append('edit-limit-fails-atomically-and-next-version-recovers')

        change('func broken(\n return 7\n')
        assert request()['result'] == []
        cases.append('document-with-syntax-error-stays-untouched')
        client.send('textDocument/didClose', {'textDocument': {'uri': path.as_uri()}})
        assert request()['error']['code'] == -32602
        assert path.read_bytes() == disk
        cases.append('closed-document-and-disk-protection')
        report['status'] = 'passed'
        print(f'PASS {len(cases)} native formatting protocol scenarios')
    finally:
        report['stderr'] = client.stop()
        (out / 'result.json').write_text(json.dumps(report, indent=2) + '\n', encoding='utf8')
        (out / 'transcript.json').write_text(json.dumps(client.transcript, ensure_ascii=False), encoding='utf8')


if __name__ == '__main__':
    main()
