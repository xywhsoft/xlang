"""Use declared names and concrete types for tagged enum signature help."""
from check_lsp_empty_argument import CompletionDocument, position, run_completion_cases
from check_lsp_enum_members import TYPES, MAIN, TAIL


def exercise(client, entry, shared, cases):
    original = TYPES + MAIN + 'auto x=Packet.zzPair(1, "x")' + TAIL
    doc = CompletionDocument(client, entry, shared, original)
    doc.check(True)

    def query(expr, label=None, active=None, params=(), header=TYPES + MAIN):
        raw = header + 'auto x=' + expr + TAIL
        doc.change(raw.replace('|', ''))
        result = client.call('textDocument/signatureHelp', dict(textDocument=doc.doc,
            version=doc.version, position=position(doc.source, raw.index('|'))))
        if label is None:
            assert result is None, (expr, result)
        else:
            assert result and result['activeSignature'] == 0, (expr, result)
            row, = result['signatures']
            assert row['label'] == label and result.get('activeParameter') == active, (expr, result)
            assert [p['label'] for p in row['parameters']] == list(params), row
        cases.append(expr)

    packet = 'Packet.zzPair(int key, string value) as Packet'
    for call, slot in (('Packet.zzPair(|', 0), ('Packet.zzPair(|1,"x")', 0),
                       ('Packet.zzPair(1,|', 1), ('Packet.zzPair(1,|"x")', 1),
                       ('Packet.zzPair(1,/* , ) */|)', 1), ('Packet.zzPair(1,"x",|)', None)):
        query(call, packet, slot, ('int key', 'string value'))
    query('Packet.zzSingle(|)', 'Packet.zzSingle() as Packet')
    query('Result::<string>.zzEmpty(|', 'Result::<string>.zzEmpty() as Result<string>')
    for arg in ('string', 'int', 'array<Result<int>>'):
        prefix = f'Result::<{arg}>'
        signature = f'{prefix}.zzOk({arg} value) as Result<{arg}>'
        for args in ('(|', '(|)', '(/* 😀 */ |)'):
            query(prefix+'.zzOk'+args, signature, 0, (arg+' value',))
        query(prefix+'.zzError("test",|)', prefix+f'.zzError(string message, int reason) as Result<{arg}>',
              1, ('string message', 'int reason'))
    head = '\ufeff' + (TYPES+MAIN).replace('zzPair', '构造').replace('string value', 'string 值').replace('\n', '\r\n')
    query('Packet.构造(1,|"😀")', 'Packet.构造(int key, string 值) as Packet', 1, ('int key', 'string 值'), head)
    for bad in ('Status.zzGood(|)', 's.zzGood(|)', 'p.zzPair(1,|)', 'Packet.zzMissing(|)',
                'Packet?.zzPair(|)', 'Result.zzOk(|)', 'Result::<Missing>.zzOk(|)',
                'Result::<int,string>.zzOk(|)', 'Packet.zzPair(key=1,|)', 'Packet.zzPair(1,value=|)'):
        query(bad)
    doc.change(original)
    start = original.index('string value')
    doc.edit(start, start+12, 'string text')
    for name in ('text', 'value'):
        result = client.call('textDocument/signatureHelp', dict(textDocument=doc.doc,
            version=doc.version, position=position(doc.source, doc.source.index(', "x"')+1)))
        assert result['signatures'][0]['label'] == packet.replace('value', name), result
        cases.append('payload parameter ' + name)
        if name == 'text':
            doc.edit(start, start+11, 'string value')
    assert doc.source == original
    doc.check(True)


if __name__ == '__main__':
    run_completion_cases(exercise, 'enum signature', __doc__)
