"""Check expression completion in control headers and before then."""
from check_lsp_empty_argument import HEAD, TAIL, CompletionDocument, location, run_completion_cases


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

    # A new empty header directly before the enclosing block delimiter
    # must leave the tail and the ordinary parser's error intact.
    for expr in ('if ▏', 'if ▏ then', 'while ▏ // draft', 'for x in ▏', 'if (▏)',
                 'if not ▏', 'if zzLocal == ▏', 'if true and ▏ then',
                 'if true\n while ▏\nelse\n return 2\nend\n return 0',
                 'if true\n if ▏\nelseif false\n return 2\nend\n return 0'):
        query(header + expr + TAIL)
        doc.check(False)
    query('\ufeff' + (header.replace('zzReady', '就绪') + 'if /*😀*/ ▏' + TAIL).replace('\n', '\r\n'), '就绪')
    doc.check(False)
    for expr in ('if zzR', 'while zzR', 'if (zzR)', 'if zzR then', 'if not zzR'):
        source = header + expr + TAIL
        at = source.rindex('zzR')
        doc.change(source)
        answer = doc.complete(at + 3)
        assert answer['available'] and answer['prefix'] == 'zzR', (source, answer.get('error'))
        assert answer['replacementRange'] == location(entry, source, 'zzR', at)['range']
        item, = [v for v in answer['items'] if v['label'] == 'zzReady']
        assert item['data']['declaration'] == location(entry, source, 'zzReady')
        doc.check(False)
        cases.append('open-' + expr)
    for expr in ('if ▏\n int next =', 'if ▏\n return 0', 'if ▏\n // note\n bad (',
                 'if ▏\nend\nend\nend', 'while /*▏*/', 'if ▏then', 'if ▏ 5'):
        query(header + expr + TAIL, None)
    doc.change(header + 'if ' + TAIL)
    at = len(header) + 3
    for _ in range(2):
        doc.check(False)
        name = doc.expect(at, 'zzReady')
        doc.edit(at, at, name)
        doc.check(False)
        rest = ' then return 1 end\n return 0'
        doc.edit(at + len(name), at + len(name), rest)
        doc.check(True)
        doc.edit(at, at + len(name + rest), '')
        assert doc.source == header + 'if ' + TAIL
    doc.check(False)
    cases.append('insert-repair-and-undo-open-header')


if __name__ == '__main__':
    run_completion_cases(exercise, 'condition', __doc__)
