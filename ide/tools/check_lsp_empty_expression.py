"""Check zero-width value completion, original diagnostics and incremental edits."""
from check_lsp_empty_argument import HEAD, TAIL, CompletionDocument, run_completion_cases


def exercise(client, entry, shared, cases):
    header = HEAD.removesuffix('return ')
    original = header + 'int copy =  // keep\n return copy' + TAIL
    doc = CompletionDocument(client, entry, shared, original)
    gap = doc.source.index(' // keep')
    doc.check(False)
    for _ in range(2):
        name = doc.expect(gap)
        doc.check(False)
        doc.edit(gap, gap, name)
        assert 'int copy = zzLocal // keep' in doc.source
        doc.check(True)
        doc.edit(gap, gap + len(name), '')
        assert doc.source == original
        doc.check(False)
    cases.append('insert-check-undo-twice')

    def query(marked, label='zzLocal', suffix=''):
        offset = marked.index('▏')
        doc.change(marked.replace('▏', ''))
        doc.expect(offset, label, suffix)
        cases.append(marked[offset-24:offset+12])

    for expr in ('return ▏', 'return\t▏;', 'return ▏ // note', 'return ▏; return 1',
                 'return/* gap */▏', 'return /* + /* = */ */ ▏', 'int copy=▏; return copy',
                 'zzLocal = ▏', 'zzLocal +=▏', 'zzLocal ?= ▏', 'assert ▏', 'throw ▏',
                 'return true and ▏', 'return false or ▏', 'return not ▏',
                 'return (zzLocal + ▏)', 'return plus(5 + ▏)', 'return plus(5 + ▏, 1)',
                 'return plus(zzLocal + ▏', 'return zzLocal /▏', 'return 2*▏',
                 'return zzLocal == ▏', 'return zzLocal < ▏', 'return 5 - ▏ // next'):
        query(header + expr + TAIL)
    query('\ufeff' + (header.replace('zzLocal', '结果') + 'return /* 😀 */ ▏' + TAIL).replace('\n', '\r\n'), '结果')
    query(header + 'return ▏zzLocal' + TAIL, suffix='zzLocal')
    for expr in ('return▏', 'returnz ▏', 'return\n ▏', 'return ▏ zzLocal', 'return /* ▏ */',
                 'return // ▏', 'return " = ▏"', 'return 1 // = ▏', 'return 1 + ▏ 2',
                 'return ▏ /* next */ zzLocal', 'int x = ▏ /* gap */ 1', 'return (▏)',
                 'return 3 /* gap */ ▏', 'return 1 +\n ▏', 'int zzLocal ▏', 'return 1 + /*▏'):
        query(header + expr + TAIL, None)
    query(header + 'return ▏zzLocal' + TAIL, suffix='zzLocal')
    doc.check(True)
    cases.append('unmodified-check-after-declines')


if __name__ == '__main__':
    run_completion_cases(exercise, 'empty-expression', __doc__)
