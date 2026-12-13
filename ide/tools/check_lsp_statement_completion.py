"""Verify scoped completion between statement separators in an unsaved file."""
from check_lsp_empty_argument import HEAD, TAIL, CompletionDocument, location, run_completion_cases


HEADER = HEAD.removesuffix('return ')
FOOTER = '\n return zzLocal' + TAIL


def exercise(client, entry, shared, cases):
    original = HEADER + '  // keep' + FOOTER
    doc = CompletionDocument(client, entry, shared, original)
    gap = original.index(' // keep')
    doc.check(True)
    for _ in range(2):
        name = doc.expect(gap)
        doc.check(True)
        doc.edit(gap, gap, name)
        assert doc.source == HEADER + ' zzLocal // keep' + FOOTER
        doc.edit(gap+len(name), gap+len(name), ' = plus(1)')
        doc.check(True)
        doc.edit(gap, gap+len(name+' = plus(1)'), '')
        assert doc.source == original
        doc.check(True)
    cases.append('insert-assignment-check-and-undo-twice')

    def query(body, name='zzLocal', before=HEADER, after=FOOTER, suffix=''):
        marked = before + body + after
        doc.change(marked.replace('▏', ''))
        at = marked.index('▏')
        doc.expect(at, name, suffix)
        cases.append(body[:65])
        return at

    for body in ('▏', '\n▏', '▏;', 'zzLocal = 1;▏;', 'zzLocal = 1; ▏; zzLocal = 2',
                 '/* before */▏// keep', '▏ /* after /* nested */ */ ;',
                 '/* 😀 */ ▏ /* ; */ // keep', '// previous\n\t▏', '▏\n // keep',
                 'if true then\n  ▏\n end', 'if true then\n else\n  ▏\n end',
                 'while true\n  ▏\n  break\n end', 'if true then\n  while true\n   ▏\n  end\n end'):
        query(body)
    query('▏zzLocal', suffix='zzLocal')
    query('▏', 'argValue', 'func outer(int argValue) as int\n ', '\n return argValue'+TAIL)
    query('\t▏ // 说明', '数量', '\ufeff'+HEADER.replace('zzLocal', '数量').replace('\n', '\r\n'),
          FOOTER.replace('zzLocal', '数量').replace('\n', '\r\n'))
    query('for loopItem in [1,2]\n  ▏\n end', 'loopItem')
    query('if true then\n int onlyHere=2\n ▏\n end', 'onlyHere')
    for body in ('if true then\n int onlyHere=2\n else\n ▏\n end',
                 'if true then\n int onlyHere=2\n end\n ▏', '▏\n int onlyHere=3',
                 'for onlyHere in [1,2]\n end\n ▏'):
        at = query(body)
        labels = {row['label'] for row in doc.complete(at)['items']}
        assert 'onlyHere' not in labels and 'plus' in labels, labels

    # The innermost declaration must win, including after an incremental
    # deletion of the shadowing definition without reopening the editor.
    shadow = ' int zzLocal=2\n'
    original = HEADER + 'if true then\n' + shadow + ' \n end' + FOOTER
    doc.change(original)
    start = original.index(shadow)
    at = start+len(shadow)+1
    value = doc.complete(at)
    local, = [item for item in value['items'] if item['label']=='zzLocal']
    assert local['data']['declaration'] == location(entry, original, 'zzLocal', original.index('zzLocal', start))
    doc.edit(start, start+len(shadow), '')
    doc.expect(at-len(shadow))
    cases.append('shadowing-and-incremental-scope-change')

    for body in ('// ▏', '/* ▏ */', '/* outer\n /* inner */ ▏\n */', '"▏"', '▏ /* text */ plus(1)',
                 '▏ 7', '▏ then', 'zzLocal ▏', 'zzLocal=1 ▏', 'return\n ▏', 'return 1 +\n ▏',
                 'int value=\n ▏', 'return (\n ▏\n )', 'if true then ▏\n end', '▏ /* unclosed'):
        query(body, None)
    query('\n\n  ▏\n', None, '', HEAD+'zzLocal'+TAIL)
    query('class Sample\n  ▏\nend\n', None, '', HEAD+'zzLocal'+TAIL)
    doc.change(HEADER+'zzLocal = plus(1)'+FOOTER)
    doc.check(True)
    cases.append('unmodified-check-after-declines')


if __name__ == '__main__':
    run_completion_cases(exercise, 'statement', __doc__)
