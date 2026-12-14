"""Future operations, callback specialization and contextual keyword boundaries."""
from check_lsp_empty_argument import CompletionDocument, run_completion_cases
from check_lsp_builtin_members import member, hint, TAIL
from check_lsp_channel_members import expect_hint

HEAD = '''func stringify(int value) as string
 return value.toString()
end
func recover(error failure) as int
 return 0
end
func finish()
end
func read(future<int> pending) as int
 '''
METHODS = {'waitTimeout': 'func(int) as bool', 'waitUntil': 'func(int) as bool',
           'setDebugName': 'func(string) as bool', 'error': 'func() as error', 'debugName': 'func() as string',
           'then': 'func(func(int) as U) as future<U>', 'catch': 'func(func(error) as int) as future<int>',
           'finally': 'func(func()) as future<int>'}
for names, result in (('wait cancel isDone isPending isCancelled isFailed', 'bool'),
                      ('state status createTimeMs completeTimeMs pendingContinuations', 'int')):
    METHODS.update({name: 'func() as ' + result for name in names.split()})


def exercise(client, entry, shared, cases):
    original = HEAD + 'auto x=pending.then(stringify)' + TAIL
    doc = CompletionDocument(client, entry, shared, original)
    doc.check(True)
    for prefix in ('', 'wait', 'is', 'c', 'set', 'err', 'de', 'st', 'pending', 'unknown'):
        expr = 'auto x=pending.' + prefix + '|Old('
        rows = member(doc, expr, HEAD)
        assert sorted(rows) == sorted((k, 2, v) for k, v in METHODS.items() if k.startswith(prefix)), (expr, rows)
        cases.append(expr)
    for name, arg in (('then', 'stringify'), ('catch', 'recover'), ('finally', 'finish')):
        call = f'pending.{name}({arg})'
        doc.change(HEAD + 'auto x=' + call + TAIL)
        doc.check(True)
        offset = doc.source.index('pending.'+name) + len('pending.')
        for i in (0, 2, len(name)):
            result = doc.complete(offset+i)
            row, = [r for r in result['items'] if r['label'] == name]
            assert row['detail'] == METHODS[name], row
            span = result['replacementRange']
            assert span['end']['character']-span['start']['character'] == len(name), span
            cases.append(call + ' cursor ' + str(i))
        rows = member(doc, 'auto x=pending.' + name + '|(', HEAD)
        assert (name, 2, METHODS[name]) in rows, rows
        cases.append('open call ' + name)
    for expr, label, active in (
            ('pending.wait(|)', 'pending.wait() as bool', None),
            ('pending.waitTimeout(|1)', 'pending.waitTimeout(int timeoutMs) as bool', 0),
            ('pending.waitUntil(|', 'pending.waitUntil(int deadlineMs) as bool', 0),
            ('pending.setDebugName(|)', 'pending.setDebugName(string name) as bool', 0),
            ('pending.then(|', 'pending.then(func(int) as U callback) as future<U>', 0),
            ('pending.catch(|recover)', 'pending.catch(func(error) as int callback) as future<int>', 0),
            ('pending.finally(/* 😀 */|)', 'pending.finally(func() callback) as future<int>', 0),
            ('pending.then(stringify).then(|)', 'pending.then(stringify).then(func(string) as U callback) as future<U>', 0)):
        expect_hint(doc, HEAD, expr, label, active)
        cases.append(expr)
    for expr in ('pending.then(callback=|)', 'pending.waitTimeout(time=|)', 'pending?.then(|)', 'pending.unknown(|)'):
        assert hint(doc, expr, HEAD) is None, expr
        cases.append('decline ' + expr)
    for expr in ('pending.wa|Old=1', 'auto x=pending?.th|Old()', 'auto x=pending.wa|Old[0]'):
        assert not member(doc, expr, HEAD), expr
        cases.append('decline ' + expr)
    for word in ('then', 'catch', 'finally', 'end'):
        raw = HEAD + 'if true then\n return 0\nend\n try\n return 1\ncatch err\n return 2\nfinally\n finish()\nend\nend\n'
        doc.change(raw)
        assert not doc.complete(raw.index(word, len(HEAD))+2)['items'], word
        cases.append('control ' + word)
    head = 'import concurrent\nfunc read(channel<string> pipe) as int\n '
    rows = member(doc, 'auto x=pipe.recvAsync().th|Old()', head)
    assert rows == [('then', 2, 'func(func(ChannelReceiveResult<string>) as U) as future<U>')], rows
    cases.append('async channel result')
    doc.change(original)
    start = original.index('future<int>')+7
    for old, new in (('int', 'string'), ('string', 'int')):
        doc.edit(start, start+len(old), new)
        row, = doc.complete(doc.source.index('.then')+3)['items']
        assert row['detail'] == METHODS['then'].replace('int', new), row
        doc.check(new == 'int')
        cases.append('changed future payload ' + new)


if __name__ == '__main__':
    run_completion_cases(exercise, 'future members', __doc__)
