"""Exercise intrinsic container methods against the native support matrix."""
from check_lsp_empty_argument import CompletionDocument, run_completion_cases
from check_lsp_builtin_members import member, hint, TAIL

HEAD = ('func read(array<int> data,array<var> loose,list<string> names,dict<int> ids,'
        'set<int> seen,array<array<int>> matrix,var unknown) as int\n ')
ARRAY = 'push append insert remove removeValue pop take clear reserve swap contains'


def exercise(client, entry, shared, cases):
    original = HEAD + 'data.insert(1,2)' + TAIL
    doc = CompletionDocument(client, entry, shared, original)
    doc.check(True)
    for name, expected in (('data', ARRAY + ' capacity resize trim indexOf reverse'), ('loose', ARRAY),
                           ('names', 'remove take clear trim trimTo contains'),
                           ('ids', 'remove contains take clear capacity reserve trim'),
                           ('seen', 'add remove contains clear capacity reserve trim isDisjoint')):
        rows = member(doc, 'auto x=' + name + '.|', HEAD)
        methods = [key for key, kind, detail in rows if kind == 2 and key != 'toString']
        assert sorted(methods) == sorted(expected.split()), (name, rows)
        cases.append(name + ' methods')

    for expr, detail in (('data.ins|Old(1,2)', 'func(int,int) as bool'),
                         ('data.po|Old()', 'func() as int'), ('data.ind|Old(1)', 'func(int) as int'),
                         ('loose.pus|Old(1)', 'func(var) as bool'), ('loose.po|Old()', 'func() as var'),
                         ('names.trimT|Old(3)', 'func(int) as int'), ('names.trim|Old()', 'func() as int'),
                         ('ids.con|Old("a")', 'func(string) as bool'), ('ids.tak|Old("a")', 'func(string) as var'),
                         ('seen.isD|Old(seen)', 'func(set<int>) as bool'),
                         ('matrix.ins|Old(0,data)', 'func(int,array<int>) as bool')):
        rows = member(doc, 'auto x=' + expr, HEAD)
        assert len([r for r in rows if r[1:] == (2, detail)]) == 1, (expr, rows)
        cases.append(expr)

    for expr, params, result, active in (
            ('data.insert(|', 'int index, int value', 'bool', 0),
            ('data.insert(1,|2)', 'int index, int value', 'bool', 1),
            ('data.remove(0,|', 'int index, int count = ...', 'bool', 1),
            ('data.swap(1,/* 😀 */|)', 'int first, int second', 'bool', 1),
            ('data.pop(|)', '', 'int', None), ('loose.push(|)', 'var value', 'bool', 0),
            ('names.contains(|)', 'string value', 'bool', 0), ('names.remove(|)', 'int key', 'bool', 0),
            ('ids.remove(|)', 'string key', 'bool', 0), ('ids.take(|)', 'string key', 'var', 0),
            ('seen.remove(|)', 'int value', 'bool', 0), ('seen.isDisjoint(|)', 'set<int> other', 'bool', 0),
            ('matrix.insert(1,|)', 'int index, array<int> value', 'bool', 1)):
        value = hint(doc, expr, HEAD)
        label = expr.split('(')[0] + '(' + params + ') as ' + result
        assert value and value['signatures'][0]['label'] == label and value.get('activeParameter') == active, (expr, value)
        cases.append(expr)
    for expr in ('data.insert(index=1,|)', 'data.insert(1,value=|)', 'unknown.push(|)',
                 'loose.indexOf(|)', 'names.push(|)', 'data?.insert(|)', 'seen.take(|)'):
        assert hint(doc, expr, HEAD) is None, expr
        cases.append('decline ' + expr)
    for expr in ('data.pus|Old=1', 'auto x=loose.rev|Old()', 'auto x=unknown.ins|Old(1,2)',
                 'auto x=ids.ins|Old(1,2)', 'auto x=seen?.add|Old(1)'):
        assert not member(doc, expr, HEAD), expr
        cases.append('decline ' + expr)
    doc.change(original)
    at = original.index('int')
    for new, old in (('string', 'int'), ('int', 'string')):
        doc.edit(at, at+len(old), new)
        row, = doc.complete(doc.source.index('insert')+3)['items']
        assert row['detail'] == 'func(int,' + new + ') as bool', row
        doc.check(new == 'int')
        cases.append('incremental ' + new)


if __name__ == '__main__':
    run_completion_cases(exercise, 'container members', __doc__)
