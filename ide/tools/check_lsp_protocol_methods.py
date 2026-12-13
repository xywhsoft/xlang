"""Resolve protocol methods, generic arguments and overloads from the declared receiver."""
from check_lsp_empty_argument import CompletionDocument, location, position, run_completion_cases
from check_lsp_member_assignment import verify_items


VIEW = '''protocol View<T>
 func zzPick(T left, int right) as T
 func zzPick(int left, string right) as int
 func zzEcho(T message) as T
end
'''
CALLER = 'func read(View<string> p) as int\n '
TAIL = '\n return 0\nend\n'


def expect_signature(doc, at, label, slot, param, count=1):
    reply = doc.client.call('textDocument/signatureHelp', dict(textDocument=doc.doc, version=doc.version,
                            position=position(doc.source, at)))
    if label is None:
        assert reply is None, reply
        return
    assert reply and reply.get('activeParameter') == slot and len(reply['signatures']) == count, (label, reply)
    row = reply['signatures'][reply['activeSignature']]
    assert row['label'] == label and row['parameters'][slot]['label'] == param, (label, row)


def exercise(client, entry, shared, cases):
    original = VIEW + CALLER + 'return p.zzOld(1, "x")' + TAIL
    doc = CompletionDocument(client, entry, shared, original, kinds=[2, 3, 5, 6, 7, 10, 21])
    for code in ('return p.zzOld(1, "x")', 'auto a=p.zzOld', 'return p.zzOld()', 'auto a=p.zzOld("x",1)'):
        doc.change(VIEW + CALLER + code + TAIL)
        start = doc.source.index('zzOld')
        result = doc.complete(start+2)
        assert result['available'] and result['prefix'] == 'zz', result.get('error')
        span = location(entry, doc.source, 'zzOld', start)['range']
        assert result['replacementRange'] == span
        found = {r['detail']: r for r in result['items']}
        assert len(found) == len(result['items']) == 3, result['items']
        for detail, name, declaration in [('func(string,int) as string', 'zzPick', 'zzPick(T'),
                                           ('func(int,string) as int', 'zzPick', 'zzPick(int'),
                                           ('func(string) as string', 'zzEcho', 'zzEcho(T')]:
            item = found[detail]
            assert item['label'] == name and item['kind'] == 2, item
            assert item['data']['declaration'] == location(entry, doc.source, name, doc.source.index(declaration))
            if shared:
                assert result['itemDefaults'] == {'editRange': span} and 'textEdit' not in item
            else:
                assert item['textEdit'] == {'range': span, 'newText': name}
        if code.startswith('return p.zzOld(1'):
            doc.edit(start, start+5, 'zzPick')
            doc.check(True)
        cases.append(code)

    for code, label, active, param, count in [
        ('return p.zzPick(1,|)', 'p.zzPick(int left, string right) as int', 1, 'string right', 2),
        ('auto a=p.zzPick("x", |', 'p.zzPick(string left, int right) as string', 1, 'int right', 2),
        ('auto a=p.zzEcho(|)', 'p.zzEcho(string message) as string', 0, 'string message', 1),
        ('auto a=p.zzNone(|)', None, 0, None, 0),
    ]:
        text = VIEW + CALLER + code + TAIL
        doc.change(text.replace('|', ''))
        expect_signature(doc, text.index('|'), label, active, param, count)
        cases.append(code)

    for prefix in ('', 'zz', 'zzE'):
        doc.change(VIEW + CALLER + 'auto a=p.' + prefix + TAIL)
        at = doc.source.index('p.' + prefix) + 2 + len(prefix)
        result = doc.complete(at)
        assert sorted(row['label'] for row in result['items']) == (
            ['zzEcho'] if prefix == 'zzE' else ['zzEcho', 'zzPick', 'zzPick']), result
        cases.append('prefix ' + prefix)

    doc.change(VIEW + CALLER + 'p.zzOld = "x"' + TAIL)
    verify_items(doc, doc.source.index('zzOld'), 'zzOld', 'zz', {})
    cases.append('no method as write target')
    loader = 'protocol Loader\n async func zzLoad(int key) as string\nend\nfunc use(Loader p) as int\n '
    doc.change(loader + 'auto a=p.zzOld(1)' + TAIL)
    start = doc.source.index('zzOld')
    verify_items(doc, start, 'zzOld', 'zz', {'zzLoad': (2, 'func(int) as future<string>', loader.index('zzLoad'))})
    doc.edit(start, start+5, 'zzLoad')
    expect_signature(doc, start+7, 'p.zzLoad(int key) as future<string>', 0, 'int key')
    doc.check(True)
    cases.append('async invocation result')

    alias = 'typedef TextView = View<string>\n'
    for extra, receiver in [('', 'View<string>'), (alias, 'TextView')]:
        doc.change(VIEW + extra + CALLER.replace('View<string>', receiver) + 'auto a=p.zzEold("ok")' + TAIL)
        verify_items(doc, doc.source.index('zzEold'), 'zzEold', 'zzE', {
            'zzEcho': (2, 'func(string) as string', VIEW.index('zzEcho'))})
        cases.append(receiver)
    doc.change(VIEW + CALLER + 'auto a=p.zzEcho("ok")' + TAIL)
    at = doc.source.index('string> p')
    doc.edit(at, at+6, 'int')
    expect_signature(doc, doc.source.index('p.zzEcho(')+9, 'p.zzEcho(int message) as int', 0, 'int message')
    cases.append('receiver argument changed')

    impl = ('class Impl\n func zzEcho(int x) as int\n return x\n end\n'
            ' func zzExtra() as int\n return 0\n end\nend\n')
    head = 'protocol Echo\n func zzEcho(int x) as int\nend\n' + impl
    doc.change(head + 'func main(...) as int\n Echo e=Impl()\n return e.zzOld(2)\nend\n')
    start = doc.source.index('zzOld')
    verify_items(doc, start, 'zzOld', 'zz', {'zzEcho': (2, 'func(int) as int', head.index('zzEcho'))})
    doc.edit(start, start+5, 'zzEcho')
    doc.check(True)
    cases.append('concrete implementation is hidden')

    raw = ('\ufeff' + VIEW + CALLER + 'auto a=p.zzEold("😀")' + TAIL).replace('zzEcho', 'zzEcho中文').replace('\n', '\r\n')
    doc.change(raw)
    verify_items(doc, raw.index('zzEold'), 'zzEold', 'zzE', {
        'zzEcho中文': (2, 'func(string) as string', raw.index('zzEcho中文'))})
    cases.append('unicode and CRLF')

    dep = entry.with_name('dep.xl')
    client.open(dep, 'export ' + VIEW, 1)
    doc.change('import dep\n' + CALLER.replace('View<', 'dep.View<') + 'auto a=p.zzEold("hi")' + TAIL)
    start = doc.source.index('zzEold')
    for v, name in enumerate(('zzEcho', 'zzEmit'), 1):
        body = 'export ' + VIEW.replace('zzEcho', name)
        if v > 1:
            client.change(dep, body, v)
        row, = doc.complete(start+3)['items']
        assert row['label'] == name and row['detail'] == 'func(string) as string', row
        assert row['data']['declaration'] == location(dep, body, name), row
        cases.append('unsaved import ' + name)
    doc.edit(start, start+6, 'zzEmit')
    expect_signature(doc, start+7, 'p.zzEmit(string message) as string', 0, 'string message')
    doc.check(True)


if __name__ == '__main__':
    run_completion_cases(exercise, 'protocol method', __doc__)
