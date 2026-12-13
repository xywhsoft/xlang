"""Complete writable names at assignment targets without changing read semantics."""
from check_lsp_empty_argument import HEAD, TAIL, CompletionDocument, location, run_completion_cases


HEADER = ('func both() as (int,int)\n return 1,2\nend\n' +
          HEAD.removesuffix('return ').replace(' int zzLocal', ' const int zzConst=9\n int zzEmpty\n int zzLocal'))
FOOTER = '\n return zzLocal' + TAIL


def exercise(client, entry, shared, cases):
    source = HEADER + 'zzOther = 3 // keep' + FOOTER
    doc = CompletionDocument(client, entry, shared, source)

    def expect_target(start, word, prefix, expected, label='zzLocal', declaration=None):
        value = doc.complete(start + len(prefix))
        assert value['available'] and value['prefix'] == prefix, (doc.source, value.get('error'))
        span = location(entry, doc.source, word, start)['range']
        assert value['replacementRange'] == span
        items = value['items']
        assert all(v['kind'] == 6 and '__xl6_' not in v['label'] for v in items)
        assert {v['label'] for v in items} == set(expected), (doc.source, [v['label'] for v in items])
        item, = [v for v in items if v['label'] == label]
        assert item['detail'] == 'int' and item['data']['declaration'] == location(entry, doc.source, label, declaration)
        if shared:
            assert value['itemDefaults'] == {'editRange': span} and 'textEdit' not in item
        else:
            assert item['textEdit'] == {'range': span, 'newText': label}

    start = len(HEADER)
    for _ in range(2):
        doc.check(False)
        expect_target(start, 'zzOther', 'zz', ['zzEmpty', 'zzLocal'])
        doc.check(False)
        doc.edit(start, start+7, 'zzLocal')
        assert doc.source == HEADER + 'zzLocal = 3 // keep' + FOOTER
        doc.check(True)
        doc.edit(start, start+7, 'zzOther')
        assert doc.source == source
    cases.append('diagnostics-insert-check-undo-twice')

    for op in ('=', '+=', '-=', '*=', '/=', '%=', '?=', '&=', '|=', '^='):
        doc.change(HEADER + f'zzOther {op} 2' + FOOTER)
        allowed = ['zzLocal'] + (['zzEmpty'] if op == '=' else [])
        expect_target(start, 'zzOther', 'zz', allowed)
        expect_target(start, 'zzOther', '', allowed + ['arg'])
        cases.append(op)
    for pair in ('zzOther, zzEmpty = both()', 'zzEmpty, zzOther = both()'):
        doc.change(HEADER + pair + FOOTER)
        expect_target(doc.source.index('zzOther'), 'zzOther', 'zz', ['zzEmpty', 'zzLocal'])
        cases.append(pair)

    doc.change(HEADER + 'zzEmpty = 1\n zzOther += 1' + FOOTER)
    expect_target(doc.source.index('zzOther'), 'zzOther', 'zz', ['zzEmpty', 'zzLocal'])
    doc.edit(start, doc.source.index('zzOther'), '')
    expect_target(start, 'zzOther', 'zz', ['zzLocal'])
    doc.edit(start+8, start+10, '=')
    expect_target(start, 'zzOther', 'zz', ['zzEmpty', 'zzLocal'])
    doc.edit(start, start+len('zzOther = 1'), 'zzLocal = zzOther')
    read = doc.complete(doc.source.index('zzOther')+2)
    assert {i['label'] for i in read['items']} == {'zzConst', 'zzLocal'}
    doc.check(False)
    cases.append('incremental-initialization-compound-simple-and-read')

    inner = HEADER+'if true then\n int zzLocal=5\n zzOther=1\n end'+FOOTER
    doc.change(inner)
    expect_target(inner.index('zzOther'), 'zzOther', 'zz', ['zzEmpty', 'zzLocal'],
                  declaration=inner.index('zzLocal', start))
    doc.edit(inner.index('int zzLocal', start), inner.index('int zzLocal', start), 'const ')
    expect_target(doc.source.index('zzOther'), 'zzOther', 'zz', ['zzEmpty'], 'zzEmpty')
    cases.append('inner-constant-hides-outer-variable')

    method = 'class Box\n func update(int count)\n int slot=0\n other = 2\n end\nend\n'
    doc.change(method)
    expect_target(method.index('other'), 'other', '', ['count', 'slot'], 'count')
    cases.append('implicit-self-is-not-writable')
    closure = ('func f(int base) as int\n auto inc = func() as int\n  int local=3\n  other += 1\n'
               '  return base\n end\n return inc()\nend\n')
    doc.change(closure)
    expect_target(closure.index('other'), 'other', '', ['base', 'local'], 'base')
    cases.append('writable-capture')
    name = '目标'
    unicode = '\ufeff'+(HEADER.replace('zzLocal', name)+'/* 😀 */ 目旧 = 1'+FOOTER.replace('zzLocal', name)).replace('\n', '\r\n')
    doc.change(unicode)
    expect_target(unicode.index('目旧'), '目旧', '目', [name], name)
    cases.append('bom-crlf-non-bmp-and-chinese-prefix')
    doc.change(HEADER+'zzOther = missing'+FOOTER)
    expect_target(start, 'zzOther', 'zz', ['zzEmpty', 'zzLocal'])
    doc.check(False)
    doc.change(HEADER+'zzEmpty = 2\n zzLocal += zzEmpty'+FOOTER)
    doc.check(True)
    cases.append('later-error-and-normal-check-after-recovery')


if __name__ == '__main__':
    run_completion_cases(exercise, 'assignment', __doc__)
