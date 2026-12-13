"""Public import type spellings for label text, without rewriting declarations."""
from check_lsp_empty_argument import CompletionDocument, location, position, run_completion_cases


LIBRARY = '''export enum Answer<T>
 zzOk(T value)
 zzEmpty
end
export enum Status_code as int32
 zzReady=1
end
export func zzConvert(Status_code item) as Status_code
 return item
end
'''


def exercise(client, entry, shared, cases):
    dep = entry.with_name('my_dep.xl')
    doc = CompletionDocument(client, entry, shared, 'func main(...) as int\n return 0\nend\n', kinds=[20, 10])
    client.open(dep, LIBRARY, 1)

    def ask(expression, signature, expected, symbol, body=LIBRARY, active=0):
        raw = head + ' auto value=' + expression.replace('#', mod) + '\n return 0\nend\n'
        at = raw.index('|')
        doc.change(raw.replace('|', ''))
        if signature:
            result = client.call('textDocument/signatureHelp', dict(textDocument=doc.doc, version=doc.version,
                                                                    position=position(doc.source, at)))
            assert result and result.get('activeParameter') == active, (raw, result)
            row, = result['signatures']
            text = row['label']
        else:
            result = doc.complete(at)
            row, = result['items']
            assert row['label'] == symbol and row['data']['declaration'] == location(dep, body, symbol), row
            text = row['detail']
        assert text == expected.replace('#', mod), (raw, expected, text)
        assert '__xl6_import_' not in text
        cases.append((mod, expression))
        if not expression.endswith('|'):
            doc.check(True)

    for alias in ('', 'short', 'other_name', '包名', ''):
        mod = alias or 'my_dep'
        head = 'import my_dep' + (' as ' + alias if alias else '') + '\nfunc run() as int\n'
        ask('#.Status_code.zzR|eady', False, '#.Status_code', 'zzReady')
        ask('#.Answer::<string>.zzO|k("hi")', False, 'func(string) as #.Answer<string>', 'zzOk')
        ask('#.Answer::<string>.zzOk(|"hi")', True, '#.Answer::<string>.zzOk(string value) as #.Answer<string>', 'zzOk')
        ask('#.Answer::<#.Status_code>.zzO|k(#.Status_code.zzReady)', False,
            'func(#.Status_code) as #.Answer<#.Status_code>', 'zzOk')
        ask('#.Answer::<#.Status_code>.zzOk(|#.Status_code.zzReady)', True,
            '#.Answer::<#.Status_code>.zzOk(#.Status_code value) as #.Answer<#.Status_code>', 'zzOk')
        ask('#.zzC|onvert(#.Status_code.zzReady)', False, 'func(#.Status_code) as #.Status_code', 'zzConvert')
        ask('#.zzConvert(|#.Status_code.zzReady)', True, '#.zzConvert(#.Status_code item) as #.Status_code', 'zzConvert')

    mod = 'fresh'
    head = '\ufeffimport my_dep as fresh\r\nfunc run() as int\r\n'
    for v, typ in enumerate(('Updated', 'Status_code'), 2):
        body = LIBRARY.replace('Status_code', typ)
        client.change(dep, body, v)
        ask('#.zzC|onvert(#.'+typ+'.zzReady)', False, 'func(#.'+typ+') as #.'+typ, 'zzConvert', body)
        ask('#.zzConvert(|', True, '#.zzConvert(#.'+typ+' item) as #.'+typ, 'zzConvert', body)
    local = LIBRARY.replace('export ', '') + 'func run() as int\n auto value=Status_code.zzReady\n return 0\nend\n'
    doc.change(local)
    result = doc.complete(local.index('.zzReady')+4)
    item, = result['items']
    assert item['detail'] == 'Status_code' and item['data']['declaration'] == location(entry, local, 'zzReady')
    doc.check(True)
    cases.append('clear aliases when the import is removed')


if __name__ == '__main__':
    run_completion_cases(exercise, 'type display', __doc__)
