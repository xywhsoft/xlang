"""Verify native instance property access, overloads, edits and kind negotiation."""
from check_lsp_empty_argument import CompletionDocument, location, run_completion_cases
from check_lsp_member_assignment import verify_items


ACCESSORS = """get zzValue() as int
  return 3
 end
 let zzValue(int value)
 end
 let zzValue(string value)
 end
 get zzRead() as int
  return 1
 end
 let zzWrite(int value)
 end
 private get zzSecret() as int
  return 5
 end
 private let zzSecret(int value)
 end
 get zzAt(int index) as int
  return index
 end
 let zzAt(int index,int value)
 end"""
BOX = 'class Box\n ' + ACCESSORS + '\nend\n'
CHILD = 'class Base\n ' + ACCESSORS + '\nend\nclass Box extends Base\n int other\nend\n'
CALLER = ('func both() as (int,int)\n return 2,3\nend\n'
          'func main(...) as int\n auto box=Box()\n int local=0\n ')
END = '\n return 0\nend\n'
GENERIC = """class Box<T>
 T data
 get zzValue() as T
  return self.data
 end
 let zzValue(T value)
  self.data=value
 end
end
func query(Box<int> box) as int
 """


def exercise(client, entry, shared, cases):
    # The shipped older IDE does not negotiate Property, and rejects an
    # unfamiliar kind for the entire list. Its field fallback must still work.
    kinds = [2, 3, 5, 6, 7, 10, 21] if shared else None
    kind = 10 if shared else 5
    text = BOX + CALLER + 'box.zzOther = 5 // keep' + END
    doc = CompletionDocument(client, entry, shared, text, kinds=kinds)

    def item(name, accessor, detail='int'):
        pos = doc.source.index(accessor + ' ' + name + '(') + len(accessor) + 1
        return kind, detail, pos

    def setter(detail='int'):
        return kind, detail, doc.source.index('let zzValue(' + detail) + 4

    def expect(group, word='zzOther', prefix='zz'):
        expected = {}
        if group == 'read':
            expected['zzRead'] = item('zzRead', 'get')
            expected['zzValue'] = item('zzValue', 'get')
        if group == 'write':
            expected['zzWrite'] = item('zzWrite', 'let')
        if group in ('write', 'compound'):
            expected['zzValue'] = setter()
        if group == 'string':
            expected['zzValue'] = setter('string')
        start = doc.source.index(word, doc.source.index('func main'))
        value = verify_items(doc, start, word, prefix, expected)
        assert all(it['data']['symbolId'] > 0 for it in value['items'])
        return {it['label']: it['data']['symbolId'] for it in value['items']}

    doc.check(False)
    writes = expect('write')
    doc.check(False)
    at = text.index('zzOther')
    doc.edit(at, at+7, 'zzValue')
    doc.check(True)
    doc.edit(at, at+7, 'zzOther')
    assert doc.source == text
    assert writes == expect('write')
    value = text.index('5 //')
    doc.edit(value, value+1, '"five"')
    strings = expect('string')
    assert writes['zzValue'] != strings['zzValue']
    doc.edit(value, value+6, '5')
    assert writes == expect('write')
    doc.edit(at+8, at+9, '+=')
    expect('compound')
    doc.edit(at+8, at+10, '?=')
    expect('none')
    doc.edit(at+7, doc.source.index(' // keep'), '')
    reads = expect('read')
    assert reads['zzValue'] != writes['zzValue']
    cases.append('check-insert-undo-overload-compound-read')

    for header in (BOX, CHILD):
        for stmt, mode in [('local=box.zzOther', 'read'), ('box.zzOther = 3', 'write'),
                           ('box.zzOther = "hello"', 'string'), ('box.zzOther += 2', 'compound'),
                           ('box.zzOther ?= 1', 'none'), ('local,box.zzOther=both()', 'none')]:
            doc.change(header + CALLER + stmt + END)
            expect(mode)
            cases.append(('inherited ' if header == CHILD else '') + stmt)
        for stmt, ok in [('box.zzValue = "hello"', True), ('local=box.zzRead', True),
                         ('box.zzWrite = 3', True), ('box.zzValue += 4', True),
                         ('box.zzWrite += 3', False), ('box.zzRead = 3', False),
                         ('box.zzValue ?= 1', False), ('box.zzSecret = 1', False),
                         ('box.zzAt[0] = 7', True)]:
            doc.change(header + CALLER + stmt + END)
            doc.check(ok)
            cases.append((stmt, ok))

    doc.change(BOX + CALLER + 'box. = 7' + END)
    dot = doc.source.index('box. =') + 4
    verify_items(doc, dot, '', '', dict(zzValue=setter(), zzWrite=item('zzWrite', 'let')))
    doc.edit(dot, dot, 'zzV')
    verify_items(doc, dot, 'zzV', 'zzV', {'zzValue': setter()})
    doc.edit(dot+3, dot+3, 'alue')
    doc.check(True)
    cases.append('empty-prefix-to-accepted-property')

    for stmt, prefix in [('auto a=box.zzOther', 'get'), ('box.zzOther = 3', 'let'),
                         ('box.zzOther += 1', 'let'), ('box.zzOther = "bad"', None)]:
        doc.change(GENERIC + stmt + END)
        start = doc.source.index('zzOther')
        expected = {'zzValue': item('zzValue', prefix)} if prefix else {}
        verify_items(doc, start, 'zzOther', 'zz', expected)
        doc.edit(start, start+7, 'zzValue')
        doc.check(prefix is not None)
        cases.append('generic ' + stmt)

    raw = '\ufeff' + (BOX.replace('zzValue', '总数') + CALLER + '/* 😀 */ box.总尾 += 1' + END).replace('\n', '\r\n')
    doc.change(raw)
    start = raw.index('总尾')
    verify_items(doc, start, '总尾', '总', {'总数': item('总数', 'let')})
    doc.edit(start, start+2, '总数')
    doc.check(True)
    cases.append('unicode-bom-crlf')

    # Edits in a second unsaved document must invalidate the prior accessor.
    path = entry.with_name('dep.xl')
    dep = 'export ' + BOX
    client.open(path, dep, 1)
    source = 'import dep\n' + CALLER.replace('Box()', 'dep.Box()') + 'box.zzV = 3' + END
    doc.change(source)
    start = source.index('zzV')
    for version, target in enumerate(('zzValue', 'zzVolume'), 1):
        overlay = dep.replace('zzValue', target)
        if version > 1:
            client.change(path, overlay, version)
        value = doc.complete(start+3)
        row, = value['items']
        assert row['kind'] == kind and row['label'] == target and row['detail'] == 'int', row
        assert row['data']['declaration'] == location(path, overlay, target, overlay.index('let ' + target)+4)
    cases.append('unsaved-import-renamed-setter')


if __name__ == '__main__':
    run_completion_cases(exercise, 'property', __doc__)
