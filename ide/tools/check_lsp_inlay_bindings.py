"""Per-name type hints on checked, unsaved multi-result bindings."""
from check_lsp_empty_argument import CompletionDocument, position, run_completion_cases


def hints(doc, start=0, end=None):
    text = doc.source
    return doc.client.call('textDocument/inlayHint', dict(
        textDocument=doc.doc, version=doc.version,
        range=dict(start=position(text, start), end=position(text, len(text) if end is None else end))))


def typed(text, name, value):
    return dict(position=position(text, text.index(name) + len(name)), label=': ' + value, kind=1)


def exercise(client, entry, shared, cases):
    header = 'func read() as (int,string,bool)\n return 3,"hi",true\nend\n'
    body = 'auto 宽度,说明,可见=read()\n'
    doc = CompletionDocument(client, entry, shared, header + body)
    for prefix in ('', '\ufeff// 🙂\r\n'):
        for inner in (False, True):
            source = prefix + header + ('func run() as int\n string line="😀"; ' if inner else '') + body
            if inner:
                source += ' 宽度,说明,可见=read()\n return 宽度\nend\n'
            if prefix:
                source = source.replace('\r\n', '\n').replace('\n', '\r\n')
            doc.change(source)
            doc.check(True)
            expected = [typed(source, name, value) for name, value in
                        [('宽度', 'int'), ('说明', 'string'), ('可见', 'bool')]]
            assert (actual := hints(doc)) == expected, actual
            cases.append(('function' if inner else 'module') + repr(prefix))
            for n, name in enumerate(('宽度', '说明', '可见')):
                at = source.index(name) + len(name)
                assert hints(doc, at, at + 1) == [expected[n]]
                assert hints(doc, at, at) == []
                assert hints(doc, 0, at) == expected[:n]
                cases.append('bounds ' + name)
    ch = ('func run() as int\n channel<int> pipe=channel::<int>(1)\n'
          ' auto status,value=pipe.recv()\n return status\nend\n')
    doc.change(ch)
    for old, new in (('int', 'string'), ('string', 'int')):
        for mark in ('channel<', 'channel::<'):
            start = doc.source.index(mark) + len(mark)
            doc.edit(start, start + len(old), new)
        doc.check(True)
        expected = [typed(doc.source, 'status', 'int'), typed(doc.source, 'value', new + '?')]
        assert (actual := hints(doc)) == expected, actual
        cases.append('channel ' + new)
    start = doc.source.index('recv()')
    doc.edit(start, start+4, 'bad')
    assert hints(doc) is None
    doc.edit(start, start+3, 'recv')
    assert hints(doc) == expected
    cases.append('no stale result on invalid call, recovery')
    dep = entry.with_name('pair_dep.xl')
    client.open(dep, 'export ' + header, 1)
    source = 'import pair_dep\n' + body.replace('read()', 'pair_dep.read()')
    doc.change(source)
    doc.check(True)
    assert hints(doc) == [typed(source, name, value) for name, value in
                          [('宽度', 'int'), ('说明', 'string'), ('可见', 'bool')]]
    cases.append('unsaved dependency')


if __name__ == '__main__':
    run_completion_cases(exercise, 'multi-result inlay', __doc__)
