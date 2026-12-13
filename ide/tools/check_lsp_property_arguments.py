"""Complete inside indexed property arguments before selecting an overload."""
from check_lsp_empty_argument import CompletionDocument, run_completion_cases
from check_lsp_indexed_property import CALLER, CHILD, GRID, TAIL
from check_lsp_member_assignment import verify_items


def exercise(client, entry, shared, cases):
    original = GRID + CALLER + 'g.zzCell[roOld] += 2 // keep' + TAIL
    doc = CompletionDocument(client, entry, shared, original)

    def local(word='roOld', prefix='ro', label='row'):
        at = doc.source.index(word, doc.source.index(label+'=1')+len(label)+2)
        verify_items(doc, at, word, prefix, {label: (6, 'int', doc.source.index(label+'=1'))})
        return at

    doc.check(False)
    at = local()
    doc.edit(at, at+5, 'row')
    assert 'g.zzCell[row] += 2 // keep' in doc.source
    doc.check(True)
    doc.edit(at, at+3, 'roOld')
    assert doc.source == original
    local()
    doc.edit(at, at+5, '')
    doc.expect(at, 'row')
    doc.edit(at, at, 'row')
    doc.check(True)
    cases.append('insert-undo-delete-and-refill')

    for header in (GRID, CHILD):
        for code in ('auto result=g.zzCell[roOld]', 'auto result=g.zzCell?[roOld]',
                     'auto result=g.zzCell[2+roOld]', 'auto result=g.zzGrid[1,roOld]',
                     'g.zzCell[roOld] += 3', 'g.zzCell[roOld] = 7', 'g.zzWrite[roOld] = 4',
                     'g.zzGrid[roOld,2] += 1', 'g.zzCell[row]=g.zzCell[roOld]',
                     'auto result=g.zzCell[g.zzCell[roOld]]', 'auto result=g.zzData[roOld]'):
            doc.change(header + CALLER + code + TAIL)
            at = local()
            doc.edit(at, at+5, 'row')
            doc.check(True)
            cases.append(('base ' if header == CHILD else '') + code)

    for code in ('auto result=g.zzCell[|]', 'auto result=g.zzCell[|',
                 'auto result=g.zzCell[ro|', 'g.zzGrid[row, |] = 5', 'g.zzCell[|] += 1'):
        doc.change(GRID + CALLER + code.replace('|', '') + TAIL)
        at = len(GRID + CALLER) + code.index('|')
        if code.endswith('ro|'):
            local('ro', 'ro')
        else:
            doc.expect(at, 'row')
        cases.append(code)

    doc.change(GRID + CALLER + 'auto result=g.zzCell[g.zzScOld]' + TAIL)
    at = doc.source.index('zzScOld')
    verify_items(doc, at, 'zzScOld', 'zzSc', {'zzScalar': (5, 'int', doc.source.index('zzScalar'))})
    doc.edit(at, at+7, 'zzScalar')
    doc.check(True)
    cases.append('member-at-inner-cursor')

    raw = '\ufeff' + (GRID + CALLER.replace('row=', '行号=') +
                    '/* 😀 */ g.zzCell[行尾] += 1' + TAIL).replace('\n', '\r\n')
    doc.change(raw)
    at = local('行尾', '行', '行号')
    doc.edit(at, at+2, '行号')
    doc.check(True)
    cases.append('unicode-subscript')

    for code in ('auto result=g.zzMissing[roOld]', 'auto result=g.zzHidden[roOld]',
                 'auto result=missing.zzCell[roOld]', 'auto result=g.zzGrid[missing,roOld]',
                 'int bad=missing\n auto result=g.zzCell[roOld]'):
        doc.change(GRID + CALLER + code + TAIL)
        doc.expect(doc.source.index('roOld')+2, None)
        doc.check(False)
        cases.append('invalid-prerequisite ' + code)


if __name__ == '__main__':
    run_completion_cases(exercise, 'indexed property arguments', __doc__)
