"""Check built-in property and conversion completion over both edit encodings."""
from check_lsp_empty_argument import CompletionDocument, position, run_completion_cases

HEAD = 'func read(string text,array<int> data,int n,bytes blob,string? maybe) as int\n '
TAIL = '\n return 0\nend\n'


def member(doc, expr, head=HEAD):
    raw = head + expr + TAIL
    doc.change(raw.replace('|', ''))
    at = raw.index('|')
    start = raw.rindex('.', 0, at) + 1
    end = at + (3 if raw.startswith('|Old', at) else 0)
    result = doc.complete(at)
    span = dict(start=position(doc.source, start), end=position(doc.source, end))
    if result['items']:
        assert result['available'] and result['prefix'] == raw[start:at], (expr, result)
        assert result['replacementRange'] == span, (expr, result)
    for item in result['items']:
        assert item['data']['symbolId'] == 0 and 'declaration' not in item['data'], item
        if doc.shared:
            assert result['itemDefaults'] == {'editRange': span} and 'textEdit' not in item, result
        else:
            assert item['textEdit'] == {'range': span, 'newText': item['label']}, item
    return [(i['label'], i['kind'], i['detail']) for i in result['items']]


def hint(doc, expr, head=HEAD):
    raw = head + 'auto x=' + expr + TAIL
    doc.change(raw.replace('|', ''))
    return doc.client.call('textDocument/signatureHelp', dict(textDocument=doc.doc, version=doc.version,
                           position=position(doc.source, raw.index('|'))))


def exercise(client, entry, shared, cases):
    doc = CompletionDocument(client, entry, shared, HEAD + 'auto x=text.length' + TAIL,
                             kinds=[2, 3, 5, 6, 7, 10, 21] if shared else None)
    doc.check(True)
    prop = 10 if shared else 5
    length = ('length', prop, 'int')
    stringify = ('toString', 2, 'func() as string')
    for receiver in ('text', 'data', '"😀"', 'blob'):
        expr = f'auto x={receiver}.len|Old'
        rows = member(doc, expr)
        assert rows == [length], (expr, rows)
        cases.append(expr)
    for receiver in ('text', 'data', 'n', 'data[0]'):
        expr = f'auto x={receiver}.toS|Old()'
        rows = member(doc, expr)
        assert rows == [stringify], (expr, rows)
        cases.append(expr)
    for expr in ('auto x=maybe?.len|Old', 'auto x=text?.len|Old'):
        rows = member(doc, expr)
        assert rows == [('length', prop, 'int?')], (expr, rows)
        cases.append(expr)
    for expr in ('data.len|Old=2', 'text.len|Old+=1', 'auto x=maybe.len|Old', 'auto x=n.len|Old',
                 'auto x=data.siz|Old', 'auto x=text.bytez|Old', 'auto x=maybe?.toS|Old()',
                 'auto x=unknown.|', 'auto x=data.len|Old[1]'):
        rows = member(doc, expr)
        assert not rows, (expr, rows)
        cases.append('decline ' + expr)
    for call in ('text.toString(|', 'n.toString(|)', 'data.toString(/* 😀 */|)'):
        result = hint(doc, call)
        assert result and result['signatures'][0]['label'] == call.split('(')[0] + '() as string', (call, result)
        cases.append(call)
    for call in ('data.length(|)', 'text.toString(value=|)', 'n.toString(1,|)'):
        assert hint(doc, call) is None, call
        cases.append('decline ' + call)
    expr = 'auto x=data.|Old'
    rows = member(doc, expr, '\ufeff' + HEAD.replace('\n', '\r\n') + '/* 😀 */ ')
    assert length in rows and stringify in rows, rows
    start = doc.source.index('Old')
    doc.check(False)
    doc.edit(start, start+3, 'length')
    doc.check(True)
    doc.edit(start, start+6, 'toString()')
    doc.check(True)
    doc.edit(start, start+10, 'Old')
    doc.check(False)
    cases.append('UTF-16 edits and undo')


if __name__ == '__main__':
    run_completion_cases(exercise, 'built-in members', __doc__)
