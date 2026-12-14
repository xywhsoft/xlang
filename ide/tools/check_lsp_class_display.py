"""Class value spellings in cursor output, including nested type arguments."""
from check_lsp_empty_argument import CompletionDocument, location, run_completion_cases
from check_lsp_builtin_members import hint, TAIL

LIB = '''export class Thing
 int value=2
end
export enum Result<T>
 zzOk(T value)
 zzNone
end
export func zzValue(Thing item) as Thing
 return item
end
'''


def exercise(client, entry, shared, cases):
    local = LIB.replace('export ', '')
    start = 'func run() as int\n '
    doc = CompletionDocument(client, entry, shared, local + start + 'auto zzInstance=Thing()' + TAIL)
    doc.check(True)
    dep = entry.with_name('my_dep.xl')
    client.open(dep, LIB, 1)
    for alias in ('', ' as other', ' as 包名', ' as a_b'):
        mod = alias.removeprefix(' as ') if alias else 'my_dep'
        t = mod + '.Thing'
        head = '\ufeffimport my_dep' + alias + '\r\n' + start
        for expr, name, detail in (
                ('#.zzV|alue(#.Thing())', 'zzValue', 'func(#.Thing) as #.Thing'),
                ('#.Result::<#.Thing>.zzO|k(#.Thing())', 'zzOk', 'func(#.Thing) as #.Result<#.Thing>'),
                ('#.Result::<array<#.Thing>>.zzN|one()', 'zzNone', 'func() as #.Result<array<#.Thing>>')):
            raw = head + 'auto x=' + expr.replace('#', mod) + TAIL
            doc.change(raw.replace('|', ''))
            doc.check(True)
            row, = doc.complete(raw.index('|'))['items']
            assert row['label'] == name and row['detail'] == detail.replace('#', mod), row
            assert row['data']['declaration'] == location(dep, LIB, name) and row['data']['symbolId'] > 0, row
            cases.append(mod + ' ' + expr)
        for expr, label in (
                ('#.zzValue(|#.Thing())', '#.zzValue(#.Thing item) as #.Thing'),
                ('#.Result::<#.Thing>.zzOk(|', '#.Result::<#.Thing>.zzOk(#.Thing value) as #.Result<#.Thing>')):
            result = hint(doc, expr.replace('#', mod), head)
            assert result and result['signatures'][0]['label'] == label.replace('#', mod), result
            assert result['signatures'][0]['parameters'][0]['label'].startswith(t+' '), result
            cases.append(mod + ' ' + expr)
    for name in ('Thing', 'Thing2', '中文', 'Thing'):
        head = local.replace('Thing', name) + start
        doc.change(head + f'auto zzInstance={name}()\n auto y=zzInstance' + TAIL)
        doc.check(True)
        item, = doc.complete(doc.source.rindex('zzInstance')+4)['items']
        assert item['detail'] == name and item['data']['declaration'] == location(entry, doc.source, 'zzInstance'), item
        cases.append('local ' + name)
        result = hint(doc, 'zzValue(|', head)
        assert result and result['signatures'][0]['label'] == f'zzValue({name} item) as {name}', result
        cases.append('local call ' + name)


if __name__ == '__main__':
    run_completion_cases(exercise, 'class display', __doc__)
