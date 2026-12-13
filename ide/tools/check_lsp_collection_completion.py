"""Exercise collection and subscript completion on unsaved editor text."""
from check_lsp_empty_argument import HEAD, TAIL, CompletionDocument, run_completion_cases


HEADER = HEAD.removesuffix('return ') + 'auto items=[7,9,8]\n return '


def exercise(client, entry, shared, cases):
    original = HEADER + 'items[]' + TAIL
    doc = CompletionDocument(client, entry, shared, original)
    gap = original.index('[]') + 1
    for _ in range(2):
        doc.check(False)
        name = doc.expect(gap)
        doc.check(False)
        doc.edit(gap, gap, name)
        assert doc.source == HEADER + 'items[zzLocal]' + TAIL
        doc.check(True)
        doc.edit(gap, gap + len(name), '')
        assert doc.source == original
    doc.check(False)
    cases.append('insert-index-check-and-undo-twice')

    def query(expr, label='zzLocal', suffix='', header=HEADER):
        source = header + expr + TAIL
        doc.change(source.replace('▏', ''))
        doc.expect(source.index('▏'), label, suffix)
        cases.append(expr[:60])

    for expr in ('items[▏]', 'items?[▏]', 'items[ ▏ ]', 'items[▏, 1]', 'items[0, ▏]',
                 'items[ /* gap /* nested */ */ ▏ ]', 'items[▏ // keep\n]',
                 'items[ /* ] */ ▏ /* [ */ ]', 'items[▏\n]', 'items[1 + ▏]',
                 'items[items[▏]]', 'items[plus(1, ▏)]', 'plus(items[▏],1)', 'plus([7, ▏])',
                 '[▏]', '[▏,7]', '[7, ▏]', 'array<int>[▏]', '[1, ▏, 2]',
                 '{▏}', '{1, ▏}', '{▏: 7}', '{"n": ▏}', '{"a":1, ▏: 2}',
                 '{"a":1, "b":▏}', '[▏: 7]', '["n": ▏]', '[{"n": [1, ▏]}]',
                 'items[▏] + items[1]', 'items[▏] // keep'):
        query(expr)
    query('items[▏zzLocal]', suffix='zzLocal')
    query('items[ /* 😀 */ ▏ ]', '索引', header='\ufeff' + HEADER.replace(
        'zzLocal', '索引').replace('\n', '\r\n'))
    for expr in ('items[ ▏ zzLocal ]', 'items[▏ /* gap */ 1]', 'items[ ▏\n 1]',
                 'items[ /* ▏ */ ]', 'items[// ▏\n]', 'items[▏)', 'items[▏}',
                 'items[▏] + (1', 'items[▏] + items[', 'items[▏, 2 + ]',
                 '[▏ 7]', '{"n": ▏ 1}', '{"n": ▏::x}', '{1, ▏ 2}', '"items[▏]"',
                 'zzLocal: ▏', 'zzLocal::▏', 'items[' * 257 + '▏' + ']' * 257):
        query(expr, None)
    doc.change(HEADER + 'items[1]' + TAIL)
    doc.check(True)
    cases.append('normal-check-after-declines')


if __name__ == '__main__':
    run_completion_cases(exercise, 'collection', __doc__)
