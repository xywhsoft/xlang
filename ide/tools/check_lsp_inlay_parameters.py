"""Checked positional parameter names at literal arguments, in UTF-16 coordinates."""
from check_lsp_empty_argument import position
from check_lsp_inlay_bindings import CompletionDocument, hints, typed, run_completion_cases


def parameter(text, literal, name):
    return dict(position=position(text, text.index(literal)), label=name + ': ', kind=2)


def exercise(client, entry, shared, cases):
    header = 'func resize(int width,int height=10) as int\n return width+height\nend\n'
    body = ('func run() as int\n string note="🙂"; auto size=resize(800, 600)\n'
            ' int other=resize(325)\n int named=resize(height=21,width=31)\n'
            ' return resize(resize(17, 42), -55)\nend\n')
    doc = CompletionDocument(client, entry, shared, header + body)
    for prefix in ('', '\ufeff// 注释\n'):
        source = prefix + header + body
        if prefix:
            source = source.replace('\n', '\r\n').replace('width', '宽度').replace('height', '高度')
        doc.change(source)
        doc.check(True)
        width, height = ('宽度', '高度') if prefix else ('width', 'height')
        args = [('800', width), ('600', height), ('325', width), ('17', width), ('42', height), ('-55', height)]
        expected = [typed(source, 'auto size', 'int')] + [parameter(source, *item) for item in args]
        assert (actual := hints(doc)) == expected, actual
        cases.append('mixed, nested, defaults, named ' + repr(prefix))
        for i, (literal, _) in enumerate(args):
            at = source.index(literal)
            assert hints(doc, at, at + 1) == expected[i+1:i+2]
            assert hints(doc, at, at) == [] and hints(doc, 0, at) == expected[:i+1]
            cases.append('bounds ' + literal)
        shift = int(bool(prefix))
        doc.edit(shift, shift, '// shifted 😀\n')
        assert (actual := hints(doc)) == [typed(doc.source, 'auto size', 'int')] + [
            parameter(doc.source, *item) for item in args], (actual, prefix)
        cases.append('shifted range')
    source = ('func show(string title,bool silent) as int\n return 0\nend\n'
              'func show(int left,int right) as int\n return left+right\nend\n'
              'func run() as int\n int x=show("hi",false)\n int y=show(12,34)\n return show(y,56)\nend\n')
    doc.change(source)
    doc.check(True)
    expected = [parameter(source, *item) for item in
                [('"hi"', 'title'), ('false', 'silent'), ('12', 'left'), ('34', 'right'), ('56', 'right')]]
    assert (actual := hints(doc)) == expected, actual
    cases.append('resolved overload, skip identifiers')
    at = source.index('"hi"')
    doc.edit(at, at+4, 'missingArg')
    assert hints(doc) is None
    doc.edit(at, at+10, '"hi"')
    assert hints(doc) == expected
    cases.append('no stale hints on erroneous call and recovery')
    source = ('class Box\n func add(int count,bool log) as int\n return count\n end\nend\n'
              'func identity<T>(T value) as T\n return value\nend\n'
              'func run() as int\n auto box=Box()\n int n=box.add(88,true)\n return identity::<int>(99)\nend\n')
    doc.change(source)
    doc.check(True)
    assert hints(doc) == [typed(source, 'auto box', 'Box'), parameter(source, '88', 'count'),
                          parameter(source, 'true', 'log'), parameter(source, '99', 'value')]
    cases.append('method and generic')
    source = ('func take(...) as int\n return 1\nend\nfunc run() as int\n'
              ' int arg=take(123,456)\n return take(arg+5)\nend\n')
    doc.change(source)
    doc.check(True)
    assert hints(doc) == []
    cases.append('no invented variadic labels')
    dep = entry.with_name('size_dep.xl')
    client.open(dep, 'export ' + header, 1)
    source = 'import size_dep\nfunc run() as int\n return size_dep.resize(785)\nend\n'
    doc.change(source)
    doc.check(True)
    assert (actual := hints(doc)) == [parameter(source, '785', 'width')], actual
    cases.append('unsaved dependency')
    client.change(dep, 'export ' + header.replace('width', 'pixels'), 2)
    doc.check(True)
    assert (actual := hints(doc)) == [parameter(source, '785', 'pixels')], actual
    cases.append('dependency parameter changes without caller edit')


if __name__ == '__main__':
    run_completion_cases(exercise, 'literal argument inlay', __doc__)
