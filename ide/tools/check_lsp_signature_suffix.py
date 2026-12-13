"""Preserve the rest of a closed argument list when editing an earlier slot."""
from check_lsp_empty_argument import run_completion_cases
from check_lsp_signature_overloads import SignatureDocument


ONE = 'func choose(int x) as int\n return x\nend\n'
TWO = 'func choose(int x,int y) as int\n return x+y\nend\n'
THREE = 'func choose(int x,int y,int z) as int\n return x+y+z\nend\n'
MAIN = 'func main(...) as int\n return choose('
TAIL = ')\nend\n'
SINGLE = 'choose(int x) as int'
PAIR = 'choose(int x, int y) as int'
TRIPLE = 'choose(int x, int y, int z) as int'


def exercise(client, entry, offsets, cases):
    doc = SignatureDocument(client, entry, offsets)
    for defs in ONE+TWO, TWO+ONE:
        for args in ('|1,2', '1|, 2', '|, 2', 'x=|1,y=2', '|choose(1, 2), 3', '|1, /* 😀 */ 2'):
            doc.change(defs + MAIN + args + TAIL)
            doc.expect(PAIR, 0, 'int x', count=2)
            cases.append(('short-first ' if defs.startswith(ONE) else 'long-first ') + args)

    for args, active in [('|1,2,3', 0), ('1,|2,3', 1), ('1, |, 3', 1), ('1, |choose(2,3), 4', 1),
                         ('1, y=|2,z=3', 1), ('1, /* 😀 */ |2, 3', 1)]:
        doc.change(ONE + TWO + THREE + MAIN + args + TAIL)
        doc.expect(TRIPLE, active, 'int y' if active else 'int x', count=3)
        cases.append(args)

    # Nested lists, strings, comments and calls have their own comma boundaries.
    for args in ('|choose(1, 2)', '|[1,2]', '|"x,y"', '1| /* , 2 */', '|(1+2)'):
        doc.change(ONE + TWO + MAIN + args + TAIL)
        doc.expect(SINGLE, 0, 'int x', count=2)
        cases.append('nested ' + args)
    doc.change(ONE + TWO + MAIN + '1|,2,3' + TAIL)
    doc.expect(SINGLE, 0, 'int x', count=2)
    cases.append('no matching arity leaves both overloads available')
    doc.change(ONE + TWO + THREE.replace('int x,', 'string x,').replace('x+y+z', 'y+z') + MAIN + '1, |2,3' + TAIL)
    doc.expect(PAIR, 1, 'int y', count=3)
    cases.append('incompatible preceding argument')

    # Keep both the caret and total document length fixed. Only the later delimiter changes.
    doc.change(ONE + TWO + MAIN + '|1+2' + TAIL)
    doc.expect(SINGLE, 0, 'int x')
    start = doc.at
    for token, label in [(',', PAIR), ('+', SINGLE), (',', PAIR)]:
        doc.at = start+1
        doc.edit(start+2, token)
        doc.at = start
        doc.expect(label, 0, 'int x', count=2)
        cases.append('incremental suffix ' + token)

    variadic = ('func pick(string value) as int\n return 1\nend\n'
                'func pick(string value, ...) as int\n return 2\nend\n')
    for args, index, param in [('|"a",1,2', 0, 'string value'), ('"a",1,|2', 1, 'array<var> arg')]:
        doc.change(variadic + MAIN.replace('choose(', 'pick(') + args + TAIL)
        doc.expect('pick(string value, array<var> arg) as int', index, param, count=2)
        cases.append('variadic ' + args)

    for ctor, name, call, label in [
        (False, 'choose', 'auto c=Calc()\n return c.choose(|1,2)', 'c.' + PAIR),
        (True, 'Calc', 'auto c=Calc(|1,2)\n return 0', 'Calc(int x, int y)'),
    ]:
        members = ONE + TWO
        if ctor:
            members = 'create(int x)\n end\n create(int x,int y)\n end\n'
        doc.change('class Calc\n' + members + 'end\nfunc main(...) as int\n ' + call + '\nend\n')
        doc.expect(label, 0, 'int x', count=2)
        cases.append(name)

    cells = ('class Grid\n get cell(int row) as int\n return row\n end\n'
             ' get cell(int row,int column) as int\n return row+column\n end\n'
             ' let cell(int row,int value)\n end\n let cell(int row,int column,int value)\n end\nend\n'
             'func main(...) as int\n auto g=Grid()\n ')
    for code, label in [
        ('return g.cell[|1,2]', 'g.cell[int row, int column] as int'),
        ('return g.cell?[|1,2]', 'g.cell?[int row, int column] as int'),
        ('g.cell[|1,2] = 4', 'g.cell[int row, int column] = int'),
        ('g.cell[1|,2] += 4', 'g.cell[int row, int column] = int'),
        ('return g.cell[|g.cell[1,2]]', 'g.cell[int row] as int'),
    ]:
        doc.change(cells + code + '\n return 0\nend\n')
        doc.expect(label, 0, 'int row', count=2)
        cases.append(code)

    doc.change(('\ufeff' + ONE + TWO + MAIN + '|1,\n 2' + TAIL).replace('choose', '选择😀').replace('\n', '\r\n'))
    doc.expect(PAIR.replace('choose', '选择😀'), 0, 'int x', count=2)
    cases.append('BOM, CRLF, Unicode and multiline')


if __name__ == '__main__':
    run_completion_cases(exercise, 'signature suffix', __doc__)
