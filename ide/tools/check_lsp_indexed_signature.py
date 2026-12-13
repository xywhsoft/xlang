"""Show the concrete getter or setter under the caret in a class property index."""
from check_lsp_empty_argument import run_completion_cases
from check_lsp_indexed_property import CALLER, CHILD, GRID, TAIL
from check_lsp_signature_overloads import SignatureDocument


def exercise(client, entry, offsets, cases):
    doc = SignatureDocument(client, entry, offsets)
    assert doc.provider == dict(triggerCharacters=['(', ',', '['], retriggerCharacters=[')', ']'])
    grid = 'g.zzGrid[int i, int j] as int'
    cell = 'g.zzCell[int i] as int'
    plus = 'plus(int x, int y) as int'
    for head in GRID, CHILD:
        defs = head.replace(' get zzGrid(int i,int j) as int', ' get zzGrid(string key,int j) as string\n'
                            '  return key\n end\n get zzGrid(int i,int j) as int')
        source = defs + 'func plus(int x,int y) as int\n return x+y\nend\n' + CALLER
        for code, label, active, slot, count in [
            ('return g.zzCell[|]', cell, 0, 'int i', 2),
            ('return g.zzCell?[|]', 'g.zzCell?[int i] as int', 0, 'int i', 2),
            ('return g.zzCell[|', cell, 0, 'int i', 2),
            ('return g.zzGrid[1, |]', grid, 1, 'int j', 2),
            ('return g.zzGrid["k", |]', 'g.zzGrid[string key, int j] as string', 1, 'int j', 2),
            ('g.zzGrid[row, |] = 4', 'g.zzGrid[int i, int j] = int', 1, 'int j', 1),
            ('g.zzCell[|] += 4', 'g.zzCell[int i] = int', 0, 'int i', 2),
            ('g.zzCell[|] = "abc"', 'g.zzCell[string key] = string', 0, 'string key', 2),
            ('g.zzWrite[|] = 7', 'g.zzWrite[int i] = int', 0, 'int i', 1),
            ('return g.zzRead[|]', 'g.zzRead[int i] as int', 0, 'int i', 1),
            ('return g.zzCell[plus(1,|)]', plus, 1, 'int y', 1),
            ('return plus(g.zzCell[|],2)', cell, 0, 'int i', 2),
            ('return plus(g.zzData[|],2)', plus, 0, 'int x', 1),
            ('return g.zzGrid[1,g.zzData[|]]', grid, 1, 'int j', 2),
            ('return g.zzCell[g.zzGrid[row,|]]', grid, 1, 'int j', 2),
            ('return g.zzCell[plus(1,|', plus, 1, 'int y', 1),
            ('return g.zzGrid[row,|', grid, 1, 'int j', 2),
        ]:
            doc.change(source + code + TAIL)
            items = doc.expect(label, active, slot, count=count)
            if '] =' in label:
                assert all(len(item['parameters']) == active+1 for item in items), items
            cases.append(code)
        for code in ('return g.zzHidden[|]', 'return g.zzData[|]', 'return g.zzScalar[|]',
                     'return g.zzWrite[|]', 'g.zzRead[|] = 2', 'return g.zzMissing[|]',
                     'return g.zzCell[missing,|]', 'return g.zzCell[1,|]', 'return g.zzGrid[1,/* x | */2]',
                     'auto a=[1,2]\n return a[|]', 'return "g.zzCell[|]"'):
            doc.change(source + code + TAIL)
            doc.expect(None)
            cases.append(code)

    doc.change(GRID + CALLER + 'g.zzGrid[|]' + TAIL)
    doc.expect(grid, 0, 'int i', trigger='[')
    doc.edit(doc.at, '1,')
    doc.expect(grid, 1, 'int j', trigger=',')
    doc.edit(doc.at+1, '2] = 5')
    doc.expect(None)
    doc.at = doc.source.index('2] = 5')
    doc.expect('g.zzGrid[int i, int j] = int', 1, 'int j')
    doc.at -= 2
    doc.edit(doc.at+len('1,2] = 5'), ']')
    doc.at -= 1
    doc.expect(grid, 0, 'int i')
    cases.append('incremental read, insert comma, write and revert')

    params = ('class Table<T>\n T data\n get zzEntry(int key) as T\n return self.data\n end\n'
              ' let zzEntry(int key,T value)\n self.data=value\n end\nend\nfunc use(Table<string> t) as int\n ')
    for code, suffix in [('auto item=t.zzEntry[|]', ' as string'), ('t.zzEntry[|]="text"', ' = string')]:
        doc.change(params + code + TAIL)
        doc.expect('t.zzEntry[int key]' + suffix, 0, 'int key', count=1)
        cases.append(code)

    doc.change(('\ufeff' + GRID + CALLER + 'return g.zzGrid[row, |]' + TAIL).replace(
        'zzGrid', '网格😀').replace('\n', '\r\n'))
    doc.expect(grid.replace('zzGrid', '网格😀'), 1, 'int j')
    cases.append('UTF-16 label offsets with BOM and CRLF')

    dep = entry.with_name('dep.xl')
    client.open(dep, 'export ' + GRID, 1)
    doc.change('import dep\n' + CALLER.replace('Grid()', 'dep.Grid()') + 'return g.zzGrid[1,|]' + TAIL)
    doc.expect(grid, 1, 'int j')
    client.change(dep, 'export ' + GRID.replace('int j', 'int column').replace('i+j', 'i+column'), 2)
    doc.expect('g.zzGrid[int i, int column] as int', 1, 'int column')
    client.change(dep, 'export ' + GRID.replace('zzGrid', 'zzOther'), 3)
    doc.expect(None)
    cases.append('unsaved imported declaration changed and removed')


if __name__ == '__main__':
    run_completion_cases(exercise, 'indexed signature', __doc__)
