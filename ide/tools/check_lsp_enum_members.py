"""Enum value and constructor completion through both edit encodings."""
from check_lsp_empty_argument import CompletionDocument, location, run_completion_cases
from check_lsp_member_assignment import verify_items

TYPES = '''enum Status as int32
 zzGood=1
 zzBad=2
end
enum Result<T>
 zzOk(T value)
 zzError(string message,int reason)
 zzEmpty
end
enum Packet
 zzPair(int key,string value)
 zzSingle
end
'''
MAIN = 'func main(...) as int\n Status s=Status.zzGood\n Packet p=Packet.zzSingle()\n '
TAIL = '\n return 0\nend\n'


def exercise(client, entry, shared, cases):
    header = TYPES + MAIN
    doc = CompletionDocument(client, entry, shared, header + 'auto x=Status.zzGood' + TAIL,
                             kinds=[2, 3, 5, 6, 7, 10, 20, 21] if shared else None)
    value, ctor = (20, 20) if shared else (21, 3)
    doc.check(True)

    def query(expr, labels, head=header):
        raw = head + 'auto x=' + expr + TAIL
        doc.change(raw.replace('|', ''))
        at = raw.index('|')
        left = raw.rindex('.', 0, at) + 1
        word = doc.source[left:at] + ('Old' if raw.startswith('|Old', at) else '')
        expected = {name: (kind, detail, head.index(name)) for name, (kind, detail) in labels.items()}
        result = verify_items(doc, left, word, raw[left:at], expected)
        assert all(x['data']['symbolId'] > 0 for x in result['items'])
        cases.append(expr)
        return left, left + len(word)

    status = {'zzGood': (value, 'Status'), 'zzBad': (value, 'Status')}
    packet = {'zzPair': (ctor, 'func(int,string) as Packet'), 'zzSingle': (ctor, 'func() as Packet')}
    for expr in ('Status.|', 'Status.zz|Old', 'Status.|Old'):
        query(expr, status)
    lo, hi = query('Status.zzG|Old', {'zzGood': status['zzGood']})
    doc.check(False)
    doc.edit(lo, hi, 'zzGood')
    doc.check(True)
    doc.edit(lo, lo+6, 'zzGOld')
    doc.check(False)
    query('Status.zzMissing|', {})
    for expr in ('Packet.|', 'Packet.zz|Old()', 'Packet.zz|Old(1,"ok")', 'Packet.zz|Old(1,"ok"'):
        query(expr, packet)
    for arg in ('string', 'int', 'array<Result<int>>'):
        name = f'Result<{arg}>'
        constructors = {'zzOk': (ctor, f'func({arg}) as {name}'),
                        'zzError': (ctor, f'func(string,int) as {name}'),
                        'zzEmpty': (ctor, f'func() as {name}')}
        query(f'Result::<{arg}>.|', constructors)
        query(f'Result::<{arg}>.zz|Old("x")', constructors)
        query(f'Result::<{arg}>.zzE|Old(', {k: v for k, v in constructors.items() if k.startswith('zzE')})
    lo, hi = query('Result::<string>.zzO|Old("x")', {'zzOk': (ctor, 'func(string) as Result<string>')})
    doc.check(False)
    doc.edit(lo, hi, 'zzOk')
    doc.check(True)
    raw = '\ufeff' + header.replace('zzPair', 'zzPair中文').replace('\n', '\r\n')
    query('Packet.zzP|Old(1,"😀")', {'zzPair中文': packet['zzPair']}, raw)
    for code in ('auto x=s.zz|Old', 'auto x=p.zz|Old()', 'Status.zz|Old=2',
                 'Status.zz|Old+=1', 'auto x=Status.zz|Old()', 'auto x=Status?.zz|Old',
                 'auto x=Status.zz|Old[0]', 'auto x=Result.zz|Old("x")',
                 'auto x=Result::<Unknown>.zz|Old', 'auto x=Result::<int,string>.zz|Old',
                 'auto x=Packet::<int>.zz|Old(1,"x")'):
        src = header + code + TAIL
        doc.change(src.replace('|', ''))
        items = doc.complete(src.index('|'))['items']
        assert not items, (code, items)
        cases.append('decline ' + code)
    dep = entry.with_name('variant.xl')
    exported = 'export ' + TYPES[TYPES.index('enum Result'):TYPES.index('enum Packet')]
    client.open(dep, exported, 1)
    doc.change('import variant\nfunc f() as int\n auto x=variant.Result::<string>.zzOld("x")' + TAIL)
    start = doc.source.index('zzOld')
    for version, label in enumerate(('zzOk', 'zzOther'), 1):
        body = exported.replace('zzOk', label)
        if version > 1:
            client.change(dep, body, version)
        row, = doc.complete(start+3)['items']
        assert row['kind'] == ctor and row['label'] == label and row['detail'].startswith('func(string) as '), row
        assert row['data']['declaration'] == location(dep, body, label), row
        cases.append('unsaved import ' + label)
    doc.edit(start, start+5, 'zzOther')
    doc.check(True)


if __name__ == '__main__':
    run_completion_cases(exercise, 'enum member', __doc__)
