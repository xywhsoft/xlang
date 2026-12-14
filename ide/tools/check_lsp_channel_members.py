"""Positional channel intrinsics and typed receive results."""
from check_lsp_empty_argument import CompletionDocument, run_completion_cases
from check_lsp_builtin_members import member, hint, TAIL

HEAD = 'func read(channel<string> pipe) as int\n '
SYNC = {'close': 'func()', 'count': 'func() as int', 'isClosed': 'func() as bool'}
for op in ('send', 'recv'):
    for suffix, time in (('', ''), ('Timeout', 'int'), ('Until', 'uint64')):
        for cancel in (False, True):
            types = [s for s in ('string' if op == 'send' else '', time, 'CancellationToken' if cancel else '') if s]
            result = '(int,string?)' if op == 'recv' else 'int' if cancel else 'bool'
            SYNC[op + suffix + ('Cancel' if cancel else '')] = 'func(' + ','.join(types) + ') as ' + result
    SYNC['try'+op.title()] = SYNC[op]


def expect_hint(doc, head, expr, label, active=None):
    result = hint(doc, expr, head)
    assert result and result['activeSignature'] == 0 and len(result['signatures']) == 1, (expr, result)
    row, = result['signatures']
    assert row['label'] == label and result.get('activeParameter') == active, (expr, result)
    return [p['label'] for p in row['parameters']]


def exercise(client, entry, shared, cases):
    original = HEAD + 'auto ok=pipe.sendTimeout("text", 5)' + TAIL
    doc = CompletionDocument(client, entry, shared, original)
    doc.check(True)
    for prefix in ('', 'recv', 'send', 'try', 'recvT', 'sendU', 'is', 'co', 'cl', 'recvInto'):
        expr = 'auto x=pipe.' + prefix + '|Old'
        actual = member(doc, expr, HEAD)
        expected = [(name, 2, detail) for name, detail in SYNC.items() if name.startswith(prefix)]
        assert sorted(actual) == sorted(expected), (expr, actual)
        cases.append(expr)
    for name, detail in SYNC.items():
        rows = member(doc, 'auto x=pipe.' + name + '|Old(', HEAD)
        assert (name, 2, detail) in rows, (name, rows)
        cases.append(name)
    for expr, label, active in (
            ('pipe.send(|', 'pipe.send(string value) as bool', 0),
            ('pipe.sendTimeout("a",|)', 'pipe.sendTimeout(string value, int timeoutMs) as bool', 1),
            ('pipe.sendUntilCancel("😀",1,|', 'pipe.sendUntilCancel(string value, uint64 deadlineMs, CancellationToken token) as int', 2),
            ('pipe.recv(|)', 'pipe.recv() as (int, string?)', None),
            ('pipe.tryRecv(|', 'pipe.tryRecv() as (int, string?)', None),
            ('pipe.recvTimeoutCancel(1,|)', 'pipe.recvTimeoutCancel(int timeoutMs, CancellationToken token) as (int, string?)', 1),
            ('pipe.recvUntil(|)', 'pipe.recvUntil(uint64 deadlineMs) as (int, string?)', 0),
            ('pipe.close(|)', 'pipe.close()', None), ('pipe.count(|)', 'pipe.count() as int', None)):
        expect_hint(doc, HEAD, expr, label, active)
        cases.append(expr)
    for expr in ('pipe.send(value=|)', 'pipe.sendTimeout(value="x",|)', 'pipe.recvInto(|)',
                 'pipe.recvTimeoutInto(|)', 'pipe.recvAsync(|)', 'pipe?.recv(|)'):
        assert hint(doc, expr, HEAD) is None, expr
        cases.append('decline ' + expr)
    for expr in ('pipe.send|Old=2', 'auto x=pipe?.re|Old()', 'auto x=pipe.tryRecvInto|Old()',
                 'auto x=pipe.rec|Old[0]', 'auto x=pipe.recvAsync|Old()'):
        assert not member(doc, expr, HEAD), expr
        cases.append('decline ' + expr)
    for kind in ('bytes', 'int', 'string'):
        head = '\ufeff' + HEAD.replace('string', kind).replace('\n', '\r\n')
        rows = member(doc, '/* 😀 */ auto x=pipe.tryR|Old()', head)
        assert rows == [('tryRecv', 2, 'func() as (int,' + kind + '?)')], rows
        cases.append('receive ' + kind)
    doc.change(original)
    at = original.index('string')
    for new, old in (('int', 'string'), ('string', 'int')):
        doc.edit(at, at+len(old), new)
        items = doc.complete(doc.source.index('sendTimeout')+11)['items']
        row, = [r for r in items if r['label'] == 'sendTimeout']
        assert row['detail'] == 'func(' + new + ',int) as bool', row
        doc.check(new == 'string')
        cases.append('incremental ' + new)


if __name__ == '__main__':
    run_completion_cases(exercise, 'channel members', __doc__)
