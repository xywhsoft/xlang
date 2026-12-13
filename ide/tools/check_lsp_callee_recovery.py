"""Complete the callee or indexed member before a directly attached unclosed suffix."""
from check_lsp_empty_argument import CompletionDocument, location, run_completion_cases


HEAD = '''protocol View<T>
 func zzEcho(T message) as T
 get zzGrid(int row,int col) as int
 get zzCell(int key) as T
end
func zzNormal(int value) as int
 return value
end
func read(View<string> p) as int
 '''
TAIL = '\n return 0\nend\n'


def exercise(client, entry, shared, cases):
    doc = CompletionDocument(client, entry, shared, HEAD + 'return 0\nend\n')

    def expect(marked, label):
        doc.change(marked.replace('|', ''))
        at = marked.index('|')
        value = doc.complete(at)
        if not label:
            assert not value['available'] and not value['items'], (marked, value)
            return
        prefix = '' if marked[at-1] == '.' else 'zz'
        word = prefix + ('Old' if marked.startswith('Old', at+1) else '')
        start = at - len(prefix)
        span = location(entry, doc.source, word, start)['range']
        assert value['available'] and value['prefix'] == prefix and value['replacementRange'] == span, (marked, value)
        row, = [item for item in value['items'] if item['label'] == label]
        assert row['data']['declaration'] == location(entry, doc.source, label), row
        if shared:
            assert value['itemDefaults'] == {'editRange': span} and 'textEdit' not in row
        else:
            assert row['textEdit'] == {'range': span, 'newText': label}
        return start, start+len(word)

    for code, target in [
        ('auto x=p.zz|Old(', 'zzEcho'),
        ('auto x=p.zz|Old("hi"', 'zzEcho'),
        ('auto x=p.zz|Old( // keep )', 'zzEcho'),
        ('auto x=p.zz|Old( /* ) */ "hi"', 'zzEcho'),
        ('auto x=p.zz|Old(zzNormal(2)', 'zzEcho'),
        ('auto x=p.zz|Old (', 'zzEcho'),
        ('auto x=p.|Old(', 'zzEcho'),
        ('auto x=p.|(', 'zzEcho'),
        ('auto x=p.zz|(', 'zzEcho'),
        ('return zz|Old(1', 'zzNormal'),
        ('return zzNormal(zz|Old(1', 'zzNormal'),
        ('auto x=zzNormal(p.zz|Old("x"', 'zzEcho'),
        ('return p.zz|Old[1, 2', 'zzGrid'),
        ('auto x=p.zz|Old[1', 'zzCell'),
        ('auto x=p.zz|Old?[1', 'zzCell'),
        ('return zzNormal(p.zz|Old[1, 2)', 'zzGrid'),
    ]:
        marked = HEAD + code + TAIL
        start, end = expect(marked, target)
        before = doc.source
        doc.edit(start, end, target)
        assert doc.source == before[:start] + target + before[end:]
        doc.check(False)
        cases.append(code)

    generic = HEAD.replace('zzNormal(int value) as int', 'zzNormal<T>(T value) as T')
    expect(generic + 'return zz|Old::<int>(1' + TAIL, 'zzNormal')
    cases.append('explicit type arguments')
    raw = '\ufeff' + (HEAD.replace('zzEcho', 'zz回声') + '/* 😀 */ auto a=p.zz|Old("中文"' + TAIL).replace('\n', '\r\n')
    expect(raw, 'zz回声')
    cases.append('CRLF BOM and UTF-16')

    start, end = expect(HEAD + 'auto a=p.zz|Old("hi" // keep' + TAIL, 'zzEcho')
    doc.edit(start, end, 'zzEcho')
    doc.check(False)
    for token in (')', '', ')'):
        at = doc.source.index('"hi"')+4
        doc.edit(at, at+int(not token), token)
        doc.check(bool(token))
        row, = doc.complete(start+2)['items']
        assert row['label'] == 'zzEcho' and ' // keep' in doc.source
    cases.append('accept, close, reopen and close again')

    for code in ('p.zz|Old(1)+zzNormal(', 'p.zz|Old+zzNormal(', 'p.zz|Old(zzNormal(',
                 'p.zz|Old\n zzNormal(', 'p.zz|Old\n (1', 'p.zz|Old(1]', 'p.zz|Old[1)',
                 'p.zz|Old(1,', 'p.zz|Old[', 'p.zz|Old( /*', 'p.zz|Old("unterminated',
                 'p.zz|Old(' + '(' * 256):
        expect(HEAD + 'return ' + code + TAIL, None)
        cases.append('decline ' + code[:42])
    expect(HEAD + 'auto x=p.zz|Old("ok")' + TAIL, 'zzEcho')
    cases.append('closed call after declines')


if __name__ == '__main__':
    run_completion_cases(exercise, 'callee recovery', __doc__)
