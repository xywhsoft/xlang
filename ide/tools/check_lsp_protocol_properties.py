"""Use protocol getter and setter requirements for property completion and signatures."""
from check_lsp_empty_argument import CompletionDocument, location, run_completion_cases
from check_lsp_member_assignment import verify_items
from check_lsp_protocol_methods import expect_signature


TABLE = '''protocol Table<T>
 get zzRead() as int
 let zzWrite(int value)
 get zzName() as T
 let zzName(T value)
 get zzCount() as int
 let zzCount(int value)
 get zzCell(int key) as T
 let zzCell(int key,T value)
 get zzCell(string key) as int
 let zzCell(string key,int value)
 get zzGrid(int row,int col) as int
 let zzGrid(int row,int col,int value)
 get zzLookup(int key) as int
 let zzPut(int key,int value)
 func work(int key) as T
end
'''
HEAD = 'func use(Table<string> p) as int\n int zzLocal=1\n '
TAIL = '\n return 0\nend\n'


def exercise(client, entry, shared, cases):
    kind = 5 if shared else 10
    kinds = [2, 3, 5, 6, 7, 21] + ([] if shared else [10])
    doc = CompletionDocument(client, entry, shared, TABLE+HEAD+'p.zzOld = 4'+TAIL, kinds=kinds)

    def expect(spec):
        expected = {}
        for part in spec.split():
            access, name, index, detail = part.split('/')
            at = doc.source.index(access+' '+name+'('+index) + len(access)+1
            expected[name] = (kind, detail, at)
        start = doc.source.index('zzOld')
        verify_items(doc, start, 'zzOld', 'zz', expected)
        return start

    for code, spec, accept in [
        ('auto a=p.zzOld', 'get/zzRead//int get/zzName//string get/zzCount//int', 'zzName'),
        ('p.zzOld = 4', 'let/zzWrite//int let/zzCount//int', 'zzWrite'),
        ('p.zzOld += 4', 'let/zzCount//int', 'zzCount'),
        ('p.zzOld = "hi"', 'let/zzName//string', 'zzName'),
        ('auto a=p.zzOld[1]', 'get/zzName//string get/zzCell/int/string get/zzLookup/int/int', 'zzCell'),
        ('auto a=p.zzOld?[1]', 'get/zzName//string get/zzCell/int/string get/zzLookup/int/int', 'zzLookup'),
        ('p.zzOld[zzLocal] = "hi"', 'let/zzCell/int/string', 'zzCell'),
        ('p.zzOld[1] = 4', 'let/zzPut/int/int', 'zzPut'),
        ('p.zzOld["a"] = 7', 'let/zzCell/string/int', 'zzCell'),
        ('p.zzOld["a"] += 1', 'let/zzCell/string/int', 'zzCell'),
        ('auto a=p.zzOld[1, zzLocal]', 'get/zzGrid/int/int', 'zzGrid'),
        ('p.zzOld[1,2] = 9', 'let/zzGrid/int/int', 'zzGrid'),
        ('p.zzOld[1,2] += 1', 'let/zzGrid/int/int', 'zzGrid'),
        ('p.zzOld[1,2] = "bad"', '', None),
        ('p.zzOld[1,2,3] = 9', '', None),
        ('p.zzOld[1] ?= 3', '', None),
    ]:
        doc.change(TABLE + HEAD + code + ' // keep' + TAIL)
        start = expect(spec)
        if accept:
            doc.edit(start, start+5, accept)
            assert code.replace('zzOld', accept) + ' // keep' in doc.source
            doc.check(True)
        cases.append(code)

    doc.change(TABLE + HEAD + 'p.zzOld[1,2] = 7' + TAIL)
    start = expect('let/zzGrid/int/int')
    doc.edit(start+5, doc.source.index(TAIL), '[1]')
    expect('get/zzName//string get/zzCell/int/string get/zzLookup/int/int')
    doc.edit(start+8, start+8, ' = "ok"')
    expect('let/zzCell/int/string')
    doc.edit(start, start+5, 'zzCell')
    doc.check(True)
    cases.append('incremental property dimensions, access and type')

    for code, label, active, param, count in [
        ('auto a=p.zzCell[|]', 'p.zzCell[int key] as string', 0, 'int key', 2),
        ('auto a=p.zzCell?[|]', 'p.zzCell?[int key] as string', 0, 'int key', 2),
        ('p.zzCell[|] = 9', 'p.zzCell[string key] = int', 0, 'string key', 2),
        ('p.zzCell[|] = "hi"', 'p.zzCell[int key] = string', 0, 'int key', 2),
        ('p.zzGrid[1,|] += 7', 'p.zzGrid[int row, int col] = int', 1, 'int col', 1),
        ('return p.zzGrid[zzLocal,|', 'p.zzGrid[int row, int col] as int', 1, 'int col', 1),
        ('p.zzPut[|] = 7', 'p.zzPut[int key] = int', 0, 'int key', 1),
        ('p.zzPut[|] += 7', None, 0, None, 0),
        ('p.zzLookup[|] = 7', None, 0, None, 0),
        ('return p.zzPut[|]', None, 0, None, 0),
        ('return p.work(p.zzName[|])', 'p.work(int key) as string', 0, 'int key', 1),
    ]:
        marked = TABLE + HEAD + code + TAIL
        doc.change(marked.replace('|', ''))
        expect_signature(doc, marked.index('|'), label, active, param, count)
        cases.append(code)

    for code in ('return p.zzGrid[1,zzLOld]', 'p.zzGrid[1,zzLOld] += 2'):
        doc.change(TABLE + HEAD + code + TAIL)
        start = doc.source.index('zzLOld')
        verify_items(doc, start, 'zzLOld', 'zzL', {'zzLocal': (6, 'int', doc.source.index('zzLocal'))})
        doc.edit(start, start+6, 'zzLocal')
        doc.check(True)
        cases.append(code)

    # A non-indexed getter may return a container. Only offer it when the
    # actual key and arity can be used on that returned type.
    for header in (
        'protocol Values\n get zzText() as string\n get zzList() as array\n get zzMap() as dict\nend\n',
        'class Values\n get zzText() as string\n return "hi"\n end\n'
        ' get zzList() as array\n return [1]\n end\n get zzMap() as dict\n return {"k":1}\n end\nend\n',
    ):
        for keys, spec, accepted in [
            ('[0]', 'get/zzText//string get/zzList//array', 'zzText'),
            ('?["k"]', 'get/zzMap//dict', 'zzMap'),
            ('[1,2]', '', None),
            ('?[1,2]', '', None),
        ]:
            doc.change(header + 'func use(Values p) as int\n auto a=p.zzOld' + keys + TAIL)
            start = expect(spec)
            doc.edit(start, start+5, accepted or 'zzText')
            doc.check(bool(accepted))
            cases.append(header.split()[0] + ' container ' + keys)

    for header in (
        'protocol Text\n get zzText() as string\n let zzText(string value)\nend\n',
        'class Text\n get zzText() as string\n return "hi"\n end\n let zzText(string value)\n end\nend\n',
    ):
        for op, ok in [('+= "!"', True), ('+= 1', False), ('-= 2', False)]:
            doc.change(header + 'func use(Text p) as int\n p.zzOld ' + op + TAIL)
            start = expect('let/zzText//string' if ok else '')
            doc.edit(start, start+5, 'zzText')
            doc.check(ok)
            cases.append(header.split()[0] + ' compound ' + op)

    dep = entry.with_name('dep.xl')
    client.open(dep, 'export ' + TABLE, 1)
    doc.change('import dep\n' + HEAD.replace('Table<', 'dep.Table<') + 'p.zzOld[1,2] = 7' + TAIL)
    start = doc.source.index('zzOld')
    for version, name in enumerate(('zzGrid', 'zzMatrix'), 1):
        body = 'export ' + TABLE.replace('zzGrid', name)
        if version > 1:
            client.change(dep, body, version)
        item, = doc.complete(start+2)['items']
        assert item['label'] == name and item['kind'] == kind and item['detail'] == 'int', item
        assert item['data']['declaration'] == location(dep, body, name, body.index('let ' + name)+4)
        cases.append('unsaved ' + name)
    doc.edit(start, start+5, 'zzMatrix')
    expect_signature(doc, doc.source.index(',2]')+1, 'p.zzMatrix[int row, int col] = int', 1, 'int col')
    doc.check(True)


if __name__ == '__main__':
    run_completion_cases(exercise, 'protocol property', __doc__)
