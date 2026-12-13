"""Project verified prefix matches and recheck untracked declaration locations."""
from check_lsp_empty_argument import CompletionDocument, run_completion_cases
from check_lsp_indexed_property import CALLER, GRID, TAIL
from check_lsp_member_assignment import verify_items


def exercise(client, entry, shared, cases):
    source = GRID + CALLER + 'auto x=g.zzCell[roOld]' + TAIL
    doc = CompletionDocument(client, entry, shared, source)
    at = source.index('roOld')
    previous = 'ro'
    expected = {'row': (6, 'int', source.index('row=1'))}
    generated = None
    # Switching to a name from the compiler's virtual standard library must
    # reject the whole projected result. Later edits may reuse a fresh pool.
    for prefix, builds, views in (('ro', 1, 0), ('row', 1, 1), ('ro', 1, 2),
                                  ('__xl6D', 2, 2), ('ro', 2, 3), ('row', 2, 4),
                                  ('__xl6D', 3, 4), ('ro', 3, 5)):
        if prefix != previous:
            doc.edit(at, at+len(previous), prefix)
        previous = prefix
        if prefix == '__xl6D':
            response = doc.complete(at+len(prefix))
            assert response['available'] and response['prefix'] == prefix
            item, = response['items']
            assert item['label'] == '__xl6DynamicFieldsDefault'
            if generated is None:
                generated = item
            else:
                assert item == generated
        else:
            response = verify_items(doc, at, prefix+'Old', prefix, expected)
        work = response['analysis']
        assert (work['builds'], work['wordViews']) == (builds, views), (prefix, work)
        assert work['cursorFullParses'] == 1 and work['cursorFragmentParses'] == builds+views-1
        cases.append(f'{prefix} builds={builds} views={views}')

    # A declaration edit outside the prefix must invalidate the old type and
    # range, even when its name and the indexed property's spelling survive.
    offset = doc.source.index('int row=1')
    doc.edit(offset, offset+len('int row=1'), 'string row="key"')
    at = doc.source.index('roOld')
    result = verify_items(doc, at, 'roOld', 'ro', {'row': (6, 'string', doc.source.index('row="key"'))})
    assert result['analysis']['builds'] == 4 and result['analysis']['wordViews'] == 5
    doc.edit(at, at+5, 'row')
    doc.check(True)
    cases.append('changed-declaration-selects-string-overload')


if __name__ == '__main__':
    run_completion_cases(exercise, 'word projection', __doc__)
