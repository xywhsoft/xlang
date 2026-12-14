"""Generic channel library methods follow actual import visibility."""
from check_lsp_empty_argument import CompletionDocument, run_completion_cases
from check_lsp_builtin_members import member, hint, TAIL
from check_lsp_channel_members import SYNC, expect_hint

IMPORT = 'import concurrent\n'
BASE = 'func read(channel<string> pipe) as int\n '
HEAD = IMPORT + BASE


def exercise(client, entry, shared, cases):
    source = BASE + 'auto x=pipe.sendAsync("ok")' + TAIL
    doc = CompletionDocument(client, entry, shared, source)
    doc.check(False)
    for imported in (True, False, True):
        doc.edit(0, 0 if imported else len(IMPORT), IMPORT if imported else '')
        pos = doc.source.index('sendAsync')
        items = doc.complete(pos)['items']
        assert len(items) == len(SYNC) + (12 if imported else 0), items
        assert ('sendAsync' in [r['label'] for r in items]) == imported
        doc.check(imported)
        cases.append('incremental import ' + str(imported))
    expected = dict(SYNC)
    for op in ('sendAsync', 'recvAsync'):
        for suffix, time in (('', ''), ('Timeout', 'int'), ('Until', 'uint64')):
            for cancel in (False, True):
                name = op + suffix + ('Cancel' if cancel else '')
                types = [s for s in ('string' if op == 'sendAsync' else '', time,
                                     'CancellationToken' if cancel else '') if s]
                result = 'int' if op == 'sendAsync' else 'ChannelReceiveResult<string>'
                detail = 'func(' + ','.join(types) + ') as future<' + result + '>'
                rows = member(doc, 'auto x=pipe.' + name + '|Old(', HEAD)
                assert (name, 2, detail) in rows, (name, rows)
                expected[name] = detail
                cases.append(name)
    for prefix in ('', 'recv', 'try', 'sendA', 'recvAsyncUntil', 'recvInto', '__xl'):
        expr = 'auto x=pipe.' + prefix + '|Old'
        items = member(doc, expr, HEAD)
        assert sorted(items) == sorted((k, 2, v) for k, v in expected.items() if k.startswith(prefix)), items
        cases.append(expr)
    def handle(t):
        return '__class_handle<' + t + '>' if doc.server_version < (0, 172) else t
    received = 'future<' + handle('ChannelReceiveResult<string>') + '>'
    token = handle('CancellationToken') + ' token'
    for expr, label, active in (
            ('pipe.sendAsync(|', 'pipe.sendAsync(string value) as future<int>', 0),
            ('pipe.sendAsyncTimeout("😀",|)', 'pipe.sendAsyncTimeout(string value, int milliseconds) as future<int>', 1),
            ('pipe.sendAsyncUntilCancel("abc",1,|', 'pipe.sendAsyncUntilCancel(string value, uint64 deadlineMs, ' + token + ') as future<int>', 2),
            ('pipe.recvAsync(|)', 'pipe.recvAsync() as ' + received, None),
            ('pipe.recvAsyncUntil(|)', 'pipe.recvAsyncUntil(uint64 deadlineMs) as ' + received, 0),
            ('pipe.recvAsyncTimeoutCancel(1,|)', 'pipe.recvAsyncTimeoutCancel(int milliseconds, ' + token + ') as ' + received, 1)):
        expect_hint(doc, HEAD, expr, label, active)
        cases.append(expr)
    for expr, header in (('pipe?.recvAsync(|)', HEAD), ('pipe.recvAsync(|)', BASE),
                         ('pipe.sendAsyncTimeout(|)', BASE), ('pipe.tryRecvAsync(|)', HEAD)):
        assert hint(doc, expr, header) is None, expr
        cases.append('decline ' + expr)
    for expr in ('pipe.sendA|Old=1', 'auto x=pipe?.recvA|Old()', 'auto x=pipe.trySendA|Old()'):
        assert not member(doc, expr, HEAD), expr
        cases.append('decline ' + expr)
    doc.change(IMPORT + source)
    start = doc.source.index('string')
    for new, old in (('int', 'string'), ('string', 'int')):
        doc.edit(start, start+len(old), new)
        items = doc.complete(doc.source.index('sendAsync')+6)['items']
        row, = [r for r in items if r['label'] == 'sendAsync']
        assert row['detail'] == 'func(' + new + ') as future<int>', row
        doc.check(new == 'string')
        cases.append('incremental payload ' + new)
    shadow = IMPORT + 'class Inbox\n func recvAsync() as int\n return 1\n end\nend\nfunc read(Inbox pipe) as int\n '
    expect_hint(doc, shadow, 'pipe.recvAsync(|)', 'pipe.recvAsync() as int')
    cases.append('real class method')


if __name__ == '__main__':
    run_completion_cases(exercise, 'async channel', __doc__)
