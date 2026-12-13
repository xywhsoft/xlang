"""Resolve class property selectors from the complete list of index and value expressions."""
from check_lsp_empty_argument import CompletionDocument, location, run_completion_cases
from check_lsp_member_assignment import verify_items


PROPERTIES = """get zzData() as array
  return [4,6]
 end
 get zzScalar() as int
  return 8
 end
 get zzCell(int i) as int
  return i
 end
 let zzCell(int i,int value)
 end
 get zzCell(string key) as string
  return key
 end
 let zzCell(string key,string value)
 end
 get zzGrid(int i,int j) as int
  return i+j
 end
 let zzGrid(int i,int j,int value)
 end
 get zzRead(int i) as int
  return i
 end
 let zzWrite(int i,int value)
 end
 private get zzHidden(int i) as int
  return i
 end
 private let zzHidden(int i,int value)
 end"""
GRID = 'class Grid\n ' + PROPERTIES + '\nend\n'
CHILD = 'class Base\n ' + PROPERTIES + '\nend\nclass Grid extends Base\n int extra\nend\n'
CALLER = """func both() as (int,int)
 return 2,3
end
func main(...) as int
 auto g=Grid()
 int row=1
 """
TAIL = '\n return 0\nend\n'


def exercise(client, entry, shared, cases):
    # Negotiate Property independently of shared edit ranges.
    kind = 5 if shared else 10
    kinds = [2, 3, 5, 6, 7, 21] if shared else [2, 3, 5, 6, 7, 10, 21]
    original = GRID + CALLER + 'g.zzOld[row] = 5 // keep' + TAIL
    doc = CompletionDocument(client, entry, shared, original, kinds=kinds)

    def expect(spec, word='zzOld', prefix='zz'):
        expected = {}
        for key in spec.split():
            access, label, detail = key.split('/')
            start = doc.source.index(access + ' ' + label + '(' + ('string' if detail == 'string' else ''))
            expected[label] = (kind, detail, start + len(access) + 1)
        at = doc.source.index(word, doc.source.index('func main'))
        return verify_items(doc, at, word, prefix, expected)

    read = 'get/zzData/array get/zzRead/int get/zzCell/int'
    write = 'let/zzWrite/int let/zzCell/int'
    compound = 'let/zzCell/int'
    string_key = 'get/zzCell/string' if doc.server_version >= (0, 162) else 'get/zzData/array get/zzCell/string'
    doc.check(False)
    expect(write)
    doc.check(False)
    at = doc.source.index('zzOld')
    doc.edit(at, at+5, 'zzCell')
    assert 'g.zzCell[row] = 5 // keep' in doc.source
    doc.check(True)
    doc.edit(at, at+6, 'zzOld')
    assert doc.source == original
    expect(write)
    op = doc.source.index('= 5')
    doc.edit(op, op+1, '+=')
    expect(compound)
    doc.edit(op, op+2, '?=')
    expect('')
    doc.edit(at+6, doc.source.index(' // keep'), '"row"] = "name"')
    expect('let/zzCell/string')
    doc.edit(at+6, doc.source.index(' // keep'), 'row, 2] = 7')
    expect('let/zzGrid/int')
    doc.edit(at+5, doc.source.index(' // keep'), '[row]')
    expect(read)
    cases.append('insert-undo-change-op-type-arity-and-access')

    for header in (GRID, CHILD):
        for code, expected, name in (
                ('auto result=g.zzOld[row]', read, 'zzRead'),
                ('auto result=g.zzOld?[row]', read, 'zzCell'),
                ('auto result=g.zzOld[row+1]', read, 'zzData'),
                ('g.zzOld[row] = 9', write, 'zzWrite'),
                ('g.zzOld[row] += 1', compound, 'zzCell'),
                ('auto result=g.zzOld["k"]', string_key, 'zzCell'),
                ('g.zzOld["k"] = "value"', 'let/zzCell/string', 'zzCell'),
                ('auto result=g.zzOld[row,2]', 'get/zzGrid/int', 'zzGrid'),
                ('g.zzOld[1,row] = 4', 'let/zzGrid/int', 'zzGrid'),
                ('g.zzOld[1,row] += 4', 'let/zzGrid/int', 'zzGrid'),
                ('g.zzOld[row],row = both()', '', None),
                ('g.zzOld[row] ?= 4', '', None),
                ('g.zzOld[row,2,0] = 7', '', None),
                ('g.zzOld["key"] = 9', '', None)):
            doc.change(header + CALLER + code + TAIL)
            expect(expected)
            if name:
                at = doc.source.index('zzOld')
                doc.edit(at, at+5, name)
                doc.check(True)
            cases.append(('base ' if header == CHILD else '') + code)

    # Inserting at a member dot must leave both dimensions untouched.
    doc.change(GRID + CALLER + 'g.[1, row] = 5' + TAIL)
    at = doc.source.index('g.[') + 2
    verify_items(doc, at, '', '', {'zzGrid': (kind, 'int', doc.source.index('let zzGrid')+4)})
    doc.edit(at, at, 'zzGrid')
    doc.check(True)
    cases.append('zero-width-before-bracket')

    doc.change(GRID + CALLER + 'auto result=g.zzOld' + TAIL)
    expect('get/zzData/array get/zzScalar/int')
    cases.append('plain-access-declines-indexed-properties')
    raw = '\ufeff' + (GRID.replace('zzGrid', '网格') + CALLER + '/* 😀 */ g.网尾[1, row] += 1' + TAIL).replace('\n', '\r\n')
    doc.change(raw)
    expect('let/网格/int', '网尾', '网')
    at = raw.index('网尾')
    doc.edit(at, at+2, '网格')
    doc.check(True)
    cases.append('unicode-indexed-write')

    # A generic accessor takes the concrete value type, not the first index type.
    params = ('class Table<T>\n T data\n get zzEntry(int key) as T\n return self.data\n end\n'
              ' let zzEntry(int key,T value)\n self.data=value\n end\nend\nfunc use(Table<string> t) as int\n ')
    for code, access in [('auto item=t.zzOld[2]', 'get'), ('t.zzOld[2]="text"', 'let')]:
        doc.change(params + code + TAIL)
        at = doc.source.index('zzOld')
        verify_items(doc, at, 'zzOld', 'zz', {'zzEntry': (kind, 'string', doc.source.index(access+' zzEntry')+4)})
        doc.edit(at, at+5, 'zzEntry')
        doc.check(True)
        cases.append('generic ' + code)

    dep = entry.with_name('dep.xl')
    client.open(dep, 'export ' + GRID, 1)
    doc.change('import dep\n' + CALLER.replace('Grid()', 'dep.Grid()') + 'g.zzG[1,row] = 7' + TAIL)
    start = doc.source.index('zzG[')
    for version, name in enumerate(('zzGrid', 'zzGroup'), 1):
        overlay = 'export ' + GRID.replace('zzGrid', name)
        if version != 1:
            client.change(dep, overlay, version)
        row, = doc.complete(start+3)['items']
        assert row['label'] == name and row['kind'] == kind and row['detail'] == 'int', row
        assert row['data']['declaration'] == location(dep, overlay, name, overlay.index('let '+name)+4)
    cases.append('unsaved-indexed-setter-in-dependency')


if __name__ == '__main__':
    run_completion_cases(exercise, 'indexed property', __doc__)
