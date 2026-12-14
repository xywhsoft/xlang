"""Implicit string methods follow the native table and omit the receiver."""
from check_lsp_empty_argument import CompletionDocument, run_completion_cases
from check_lsp_builtin_members import member, hint, TAIL

HEAD = 'func read(string text,string? maybe) as int\n '
METHODS = ('byteLen compare equals contains indexOf lastIndexOf count startsWith endsWith hasAny like approx sim '
           'isUtf8 lower toLower upper toUpper trim ltrim rtrim filter replace split slice left right mid '
           'charAt byteAt repeat').split()


def exercise(client, entry, shared, cases):
    doc = CompletionDocument(client, entry, shared, HEAD + 'auto x=text.split(",")' + TAIL)
    doc.check(True)
    for receiver in ('text', '"😀"', 'text.trim()', 'text.split(",")[0]'):
        expr = f'auto x={receiver}.|'
        rows = member(doc, expr, HEAD)
        assert sorted(x[0] for x in rows if x[1] == 2) == sorted(METHODS + ['toString']), (expr, rows)
        cases.append(expr)
    for expr, detail in (('text.spl|Old(",")', 'func(string,int,int) as array<string>'),
                         ('text.toLo|Old()', 'func(int) as string'), ('text.upp|Old()', 'func(int) as string'),
                         ('text.lower|Old()', 'func(int) as string'), ('text.toU|Old()', 'func(int) as string'),
                         ('text.con|Old("😀")', 'func(string,bool,int,int) as bool'),
                         ('text.rep|Old("a","b")', 'func(string,string,int,int,int) as string'),
                         ('text.byteA|Old(0)', 'func(int,int) as uint8')):
        rows = member(doc, 'auto x=' + expr, HEAD)
        assert len([r for r in rows if r[1:] == (2, detail)]) == 1, (expr, rows)
        cases.append(expr)
    for expr in ('text.spl|Old=1', 'auto x=maybe.spl|Old(",")', 'auto x=maybe?.spl|Old(",")',
                 'auto x=text.__xl|Old', 'auto x=text.joi|Old()', 'auto x=text.for|Old()'):
        assert not member(doc, expr, HEAD), expr
        cases.append('decline ' + expr)
    for expr, params, result, active in (
            ('text.toLower(|', 'int size = ...', 'string', 0),
            ('text.split(|)', 'string sep, int size = ..., int sepSize = ...', 'array<string>', 0),
            ('text.contains("😀",|)', 'string part, bool ignoreCase = ..., int size = ..., int partSize = ...', 'bool', 1),
            ('text.replace("x",|', 'string oldText, string newText, int size = ..., int oldSize = ..., int newSize = ...', 'string', 1),
            ('text.trim().slice(1,|)', 'int start, int count = ..., int size = ...', 'string', 1)):
        value = hint(doc, expr, HEAD)
        label = expr.rsplit('(', 1)[0] + '(' + params + ') as ' + result
        assert value and value['signatures'][0]['label'] == label and value.get('activeParameter') == active, (expr, value)
        cases.append(expr)
    for expr in ('text.join(|)', 'maybe?.replace(|)', 'text.unknown(|)'):
        assert hint(doc, expr, HEAD) is None, expr
        cases.append('decline ' + expr)
    doc.change('\ufeff' + HEAD.replace('\n', '\r\n') + 'auto x=text.splOld("😀")' + TAIL)
    at = doc.source.index('splOld')
    doc.check(False)
    for word in ('spl', 'sp', 's', '', 'spl'):
        labels = [item['label'] for item in doc.complete(at+len(word))['items']]
        assert 'split' in labels and all(name.startswith(word) for name in labels), labels
        cases.append('move caret ' + word)
    doc.edit(at, at+6, 'split')
    doc.check(True)
    doc.edit(at, at+5, 'splOld')
    doc.check(False)
    cases.append('accept and undo')


if __name__ == '__main__':
    run_completion_cases(exercise, 'string members', __doc__)
