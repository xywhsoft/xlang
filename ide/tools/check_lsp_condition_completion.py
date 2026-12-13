"""Check expression completion in control headers and before then."""
from check_lsp_empty_argument import HEAD, TAIL, CompletionDocument, run_completion_cases


def exercise(client, entry, shared, cases):
    header = HEAD.removesuffix('return ') + 'bool zzReady=true\n '
    original = header + 'if  then return 1 end\n return 0' + TAIL
    doc = CompletionDocument(client, entry, shared, original)
    gap = original.index(' then')
    doc.check(False)
    for _ in range(2):
        name = doc.expect(gap, 'zzReady')
        doc.check(False)
        doc.edit(gap, gap, name)
        assert 'if zzReady then return 1 end' in doc.source
        doc.check(True)
        doc.edit(gap, gap + len(name), '')
        assert doc.source == original
        doc.check(False)
    cases.append('inline-insert-check-undo-twice')

    def query(marked, label='zzReady', suffix=''):
        offset = marked.index('▏')
        doc.change(marked.replace('▏', ''))
        doc.expect(offset, label, suffix)
        cases.append(marked[offset-18:offset+22])

    for expr in ('if ▏\n return 1\nend', 'if\t▏ then\n return 1\nend',
                 'if ▏ // note\n return 1\nend', 'if ▏ /* then */ then return 1 end',
                 'if /* if /*nested*/ */ ▏\n return 1\nend', 'if (▏)\n return 1\nend',
                 'if ( ▏ ) then return 1 end', 'if true and ▏ then return 1 end',
                 'if not ▏ then return 1 end', 'if zzLocal > ▏ then return 1 end',
                 'if false\n return 1\nelseif ▏\n return 2\nend',
                 'if false\n return 1\nelseif ▏ then\n return 2\nend',
                 'while ▏\n break\nend', 'while (▏)\n break\nend',
                 'while /* gap */▏ // note\n break\nend'):
        query(header + expr + '\n return 0' + TAIL)
    for expr in ('for x in ▏\n break\nend', 'return 2 in ▏',
                 'return match ▏\ncase 1 then 2\nelse then 0\nend'):
        query(header + expr + TAIL, 'zzLocal')
    query('\ufeff' + (header.replace('zzReady', '就绪') + 'if /*😀*/ ▏ then return 2 end\n return 0' + TAIL)
          .replace('\n', '\r\n'), '就绪')
    query(header + 'if ▏zzReady then return 1 end\n return 0' + TAIL, suffix='zzReady')
    for expr in ('if▏ then return 1 end', 'if ▏then return 1 end', 'if ▏ thenX return 1 end',
                 'if ▏ then名 return 1 end', 'if ▏ true\n return 1\nend',
                 'if ▏ /* gap */ zzReady\n return 1\nend', 'if /* ▏ */ true\n return 1\nend',
                 'if true // ▏\n return 1\nend', 'if "if ▏"\n return 1\nend',
                 'while▏\n break\nend', 'while ▏ zzReady\n break\nend',
                 'for ▏ in zzLocal\n break\nend', 'if true\nelse ▏\nend',
                 'int not_if ▏', '// if ▏', 'return (▏)'):
        query(header + expr + TAIL, None)
    doc.change(header + 'if zzReady then return 1 end\n return 0' + TAIL)
    doc.check(True)
    cases.append('unmodified-diagnostics-after-declines')


if __name__ == '__main__':
    run_completion_cases(exercise, 'condition', __doc__)
