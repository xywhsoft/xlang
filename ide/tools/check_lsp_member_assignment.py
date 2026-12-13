"""Only direct member writes suppress methods, including multi-return targets."""
from check_lsp_empty_argument import CompletionDocument, location, run_completion_cases


MEMBERS = """class Parent
 int zzParent=1
 func zzBase() as int
  return 1
 end
end
class Box extends Parent
 int zzNumber=0
 private int zzPrivate=3
 static int zzTotal=7
 static func zzStatic() as int
  return 0
 end
 func zzGet() as int
  return self.zzNumber
 end
end
func both() as (int,int)
 return 1,2
end
func main(...) as int
 auto box=Box()
 int local=5
 """
TAIL = '\n return box.zzNumber\nend\n'


def verify_items(doc, start, word, prefix, expected):
    result = doc.complete(start + len(prefix))
    assert result['available'] and result['prefix'] == prefix, (doc.source, result.get('error'))
    span = location(doc.entry, doc.source, word, start)['range']
    assert result['replacementRange'] == span
    assert sorted(row['label'] for row in result['items']) == sorted(expected), (doc.source, result['items'][:6])
    for row in result['items']:
        label = row['label']
        kind, detail, offset = expected[label]
        assert (row['kind'], row['detail']) == (kind, detail), row
        assert row['data']['declaration'] == location(doc.entry, doc.source, label, offset), row
        if doc.shared:
            assert result['itemDefaults'] == {'editRange': span} and 'textEdit' not in row
        else:
            assert row['textEdit'] == {'range': span, 'newText': label}
    return result


def exercise(client, entry, shared, cases):
    original = MEMBERS + 'box.zzOther = 7 // keep' + TAIL
    doc = CompletionDocument(client, entry, shared, original)
    field = (5, 'int', None)
    method = (2, 'func() as int', None)
    writes = dict(zzNumber=field, zzParent=field)
    reads = dict(writes, zzBase=method, zzGet=method)
    start = original.index('zzOther')
    doc.check(False)
    verify_items(doc, start, 'zzOther', 'zz', writes)
    doc.edit(start, start + 7, 'zzNumber')
    doc.check(True)
    doc.edit(start, start + 8, 'zzGet')
    doc.check(False)
    doc.edit(start, start + 5, 'zzOther')
    assert doc.source == original
    verify_items(doc, start, 'zzOther', 'zz', writes)
    cases.append('write-check-method-rejection-undo')

    for op in ('=', '+=', '-=', '*=', '/=', '%=', '?=', '&=', '|=', '^='):
        doc.change(MEMBERS + f'box.zzOther {op} 7' + TAIL)
        verify_items(doc, start, 'zzOther', 'zz', writes)
        cases.append(op)
    for pair in ('box.zzOther, local = both()', 'local, box.zzOther = both()'):
        doc.change(MEMBERS + pair + TAIL)
        at = doc.source.index('zzOther')
        verify_items(doc, at, 'zzOther', 'zz', writes)
        doc.edit(at, at+7, 'zzNumber')
        doc.check(True)
        cases.append(pair)

    doc.change(MEMBERS + 'box. = 3' + TAIL)
    verify_items(doc, start, '', '', writes)
    doc.edit(start, start, 'zz')
    verify_items(doc, start, 'zz', 'zz', writes)
    doc.edit(start+2, start+6, '')
    verify_items(doc, start, 'zz', 'zz', reads)
    doc.edit(start+2, start+2, ' = 3')
    verify_items(doc, start, 'zz', 'zz', writes)
    cases.append('dot-prefix-incremental-write-read-write')

    for text, want in (('Box.zzOther = 3', {'zzTotal': field}),
                       ('local=Box.zzOther', dict(zzTotal=field, zzStatic=method)),
                       ('local=box.zzOther', reads), ('box.zzOther().value = 4', reads),
                       ('box.zzOther[0] = 7', reads), ('box.zzNumber=box.zzOther', reads)):
        doc.change(MEMBERS + text + TAIL)
        verify_items(doc, doc.source.index('zzOther'), 'zzOther', 'zz', want)
        cases.append(text)

    raw = '\ufeff' + (MEMBERS.replace('zzNumber', '字段') + '/* 😀 */ box.字尾 = 1' +
                      TAIL.replace('zzNumber', '字段')).replace('\n', '\r\n')
    doc.change(raw)
    verify_items(doc, raw.index('字尾'), '字尾', '字', {'字段': field})
    doc.edit(raw.index('字尾'), raw.index('字尾')+2, '字段')
    doc.check(True)
    cases.append('bom-crlf-unicode')


if __name__ == '__main__':
    run_completion_cases(exercise, 'member-assignment', __doc__)
