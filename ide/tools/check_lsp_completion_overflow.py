"""Check truncation, prefix refresh and exact-size semantic completion lists."""
from check_language_definitions import position
from check_lsp_empty_argument import CompletionDocument, location, run_completion_cases


LIMIT = 4096
PREFIX = 'zzWide'
NAMES = [f'{PREFIX}{i:04d}' for i in range(LIMIT + 1)]
DECLARATIONS = [f'func {name}() as int\n return 7\nend\n' for name in NAMES]
BEFORE = 'func main(...) as int\n int localResult=7\n '
AFTER = ' // keep\n return localResult\nend\n'


def exercise(client, entry, shared, cases):
    doc = CompletionDocument(client, entry, shared, ''.join(DECLARATIONS) + BEFORE + AFTER)

    def query(prefix, incomplete, count):
        at = doc.source.index(AFTER)
        result = doc.complete(at)
        items = result['items']
        assert result['available'] and result['isIncomplete'] is incomplete, (
            result['available'], result['isIncomplete'], result.get('error'), len(items))
        assert len(items) == count and result['prefix'] == prefix, (len(items), result['prefix'])
        span = dict(start=position(doc.source, at-len(prefix)), end=position(doc.source, at))
        assert result['replacementRange'] == span
        if shared:
            assert result['itemDefaults'] == {'editRange': span}
            assert all('textEdit' not in item for item in items)
        else:
            assert all(item['textEdit'] == {'range': span, 'newText': item['label']} for item in items)
        return {item['label']: item for item in items}, result['analysis']

    first, _ = query('', True, LIMIT)
    assert 'localResult' in first and first['localResult']['data']['declaration'] == location(
        entry, doc.source, 'localResult')
    cases.append('blank-statement-keeps-local')

    at = doc.source.index(AFTER)
    doc.edit(at, at, PREFIX)
    page, built = query(PREFIX, True, LIMIT)
    omitted, = set(NAMES).difference(page)
    repeated, hit = query(PREFIX, True, LIMIT)
    assert page == repeated and hit['cacheHits'] > built['cacheHits']
    cases.append('repeated-partial-list')

    at += len(PREFIX)
    doc.edit(at, at, omitted[len(PREFIX):])
    found, new = query(omitted, False, 1)
    assert found[omitted]['data']['declaration'] == location(entry, doc.source, omitted)
    assert new['builds'] > hit['builds'] and new['wordViews'] == hit['wordViews']
    cases.append('new-prefix-recovers-omitted-name')

    doc.edit(at, at + len(omitted) - len(PREFIX), '')
    restored, _ = query(PREFIX, True, LIMIT)
    assert set(restored) == set(page)
    cases.append('backspace-restores-partial-list')

    doc.change(''.join(DECLARATIONS[:-1]) + BEFORE + PREFIX + AFTER)
    exact, _ = query(PREFIX, False, LIMIT)
    assert set(exact) == set(NAMES[:-1])
    cases.append('exactly-full-with-nonmatching-symbols')


if __name__ == '__main__':
    run_completion_cases(exercise, 'overflow', __doc__)
