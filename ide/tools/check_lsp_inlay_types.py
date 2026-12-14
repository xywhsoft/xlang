"""Class, nested generic and source-specific names for checked inlay types."""
from check_lsp_inlay_bindings import CompletionDocument, hints, typed, run_completion_cases


LIB = '''export class Item
 int n=1
end
export func make() as Item
 return Item()
end
'''


def exercise(client, entry, shared, cases):
    local = ('class Box<T>\n T data\nend\nfunc run() as int\n'
             ' auto holder=Box::<int>()\n auto collection=[holder]\n return 0\nend\n')
    doc = CompletionDocument(client, entry, shared, local)
    for cls in ('Box', 'Box2', '容器', 'some__xl6_import_Box', 'Box'):
        text = local.replace('Box', cls)
        doc.change(text)
        doc.check(True)
        exp = [typed(text, 'holder', cls + '<int>'), typed(text, 'collection', 'array<' + cls + '<int>>')]
        assert (rows := hints(doc)) == exp, rows
        assert hints(doc) == exp
        cases.append('local ' + cls)
    dep = entry.with_name('my_dep.xl')
    client.open(dep, LIB, 1)
    body = ('func run() as int\n auto single=MAKE()\n auto nested=[single]\n return 0\nend\n')
    for alias in ('my_dep', 'ui', '包名', 'my_dep'):
        name = alias + '.Item'
        text = '\ufeffimport my_dep' + (' as ' + alias if alias != 'my_dep' else '') + '\r\n'
        text += body.replace('MAKE', alias + '.make')
        doc.change(text)
        doc.check(True)
        exp = [typed(text, 'single', name), typed(text, 'nested', 'array<' + name + '>')]
        assert (rows := hints(doc)) == exp, rows
        start = text.index('nested') + len('nested')
        assert hints(doc, start, start + 1) == exp[1:]
        cases.append('module ' + alias)
    for alias in ('Item', 'Thing', '本地类型'):
        text = 'from my_dep import Item' + ('' if alias == 'Item' else ' as ' + alias) + ', make\n'
        text += body.replace('MAKE', 'make')
        doc.change(text)
        doc.check(True)
        exp = [typed(text, 'single', alias), typed(text, 'nested', 'array<' + alias + '>')]
        assert (rows := hints(doc)) == exp, rows
        cases.append('selective ' + alias)
    other = entry.with_name('my_dep_ext.xl')
    client.open(other, LIB, 1)
    both = ('import my_dep as left\nimport my_dep_ext as right\nfunc run() as int\n'
            ' auto one=left.make()\n auto two=right.make()\n return 0\nend\n')
    doc.change(both)
    doc.check(True)
    assert (rows := hints(doc)) == [typed(both, 'one', 'left.Item'), typed(both, 'two', 'right.Item')], rows
    cases.append('distinct modules with the same exported name')
    start = both.index('left.make')
    doc.edit(start, start+4, 'right')
    assert hints(doc) == [typed(doc.source, 'one', 'right.Item'), typed(doc.source, 'two', 'right.Item')]
    cases.append('edit changes module without renaming type')
    doc.change('from my_dep import make\n' + body.replace('MAKE', 'make'))
    doc.check(True)
    assert (rows := hints(doc)) == [], rows
    cases.append('no private spelling when only the factory is imported')
    doc.change(LIB.replace('export ', '') + 'func both() as (Item,string)\n return make(),"a"\nend\n'
               'func run() as int\n auto instance,title=both()\n return 0\nend\n')
    doc.check(True)
    assert hints(doc) == [typed(doc.source, 'instance', 'Item'), typed(doc.source, 'title', 'string')]
    cases.append('multi-binding with a class')


if __name__ == '__main__':
    run_completion_cases(exercise, 'inlay type labels', __doc__)
