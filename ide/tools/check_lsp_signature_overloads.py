"""Resolve the current argument after a comma or explicit argument name."""
from check_lsp_empty_argument import position, run_completion_cases


class SignatureDocument:
    def __init__(self, client, entry, offsets):
        self.client, self.entry, self.offsets = client, entry, offsets
        self.doc = dict(uri=entry.as_uri())
        self.version = 0
        caps = dict(textDocument=dict(signatureHelp=dict(contextSupport=True, signatureInformation=dict(
            activeParameterSupport=offsets, parameterInformation=dict(labelOffsetSupport=offsets)))))
        reply = client.call('initialize', dict(capabilities=caps, initializationOptions=dict(
            automaticDiagnostics=False, checkOnSave=False, backgroundWorkspaceSymbols=False)))
        self.provider = reply['capabilities']['signatureHelpProvider']
        client.send('initialized', {})

    def change(self, marked):
        self.version += 1
        self.at = marked.index('|')
        self.source = marked.replace('|', '', 1)
        action = self.client.open if self.version == 1 else self.client.change
        action(self.entry, self.source, self.version)

    def edit(self, end, text):
        span = dict(start=position(self.source, self.at), end=position(self.source, end))
        self.version += 1
        self.client.send('textDocument/didChange', dict(textDocument=dict(**self.doc, version=self.version),
                         contentChanges=[dict(range=span, text=text)]))
        self.source = self.source[:self.at]+text+self.source[end:]
        self.at += len(text)

    def expect(self, label, active=None, parameter=None, *, trigger=None, count=None):
        context = dict(triggerKind=2, triggerCharacter=trigger, isRetrigger=False) if trigger else dict(
            triggerKind=1, isRetrigger=False)
        result = self.client.call('textDocument/signatureHelp', dict(
            textDocument=self.doc, position=position(self.source, self.at), version=self.version, context=context))
        if label is None:
            assert result is None, result
            return
        assert result and result.get('activeParameter') == active, (label, active, result)
        items = result['signatures']
        assert count is None or len(items) == count, items
        item = items[result['activeSignature']]
        assert item['label'] == label, (label, item)
        if self.offsets and active is not None:
            assert item['activeParameter'] == active
        if parameter:
            span = item['parameters'][active]['label']
            if self.offsets:
                span = label.encode('utf-16-le')[span[0]*2:span[1]*2].decode('utf-16-le')
            assert span == parameter, (item, span)
        return items


def exercise(client, entry, offsets, cases):
    doc = SignatureDocument(client, entry, offsets)
    short = 'func choose(int x) as int\n return x\nend\n'
    long = 'func choose(int x,int y) as int\n return x+y\nend\n'
    call = 'func main(...) as int\n return choose('
    tail = ')\nend\n'
    label = 'choose(int x, int y) as int'
    for defs in (short+long, long+short):
        for args in ('1,|', '1, |2', '1, y=|2', 'y=|2,x=1', 'x=1, y=|2', '1, /* 😀 */ |'):
            doc.change(defs+call+args+tail)
            doc.expect(label, 1, 'int y', count=2)
            cases.append(('short-first ' if defs.startswith(short) else 'long-first ')+args)
    doc.change(short+long+call+'1|'+tail)
    doc.expect('choose(int x) as int', 0, 'int x')
    doc.edit(doc.at, ',')
    doc.expect(label, 1, 'int y', trigger=',')
    doc.at -= 1
    doc.edit(doc.at+1, '')
    doc.expect('choose(int x) as int', 0, 'int x')
    cases.append('insert-and-delete-comma')

    doc.change(short+long+call+'1, | \nend\n')
    doc.expect(label, 1, 'int y')
    cases.append('unclosed-call')
    doc.change(short+call+'1,|'+tail)
    doc.expect('choose(int x) as int', count=1)
    cases.append('no-invented-slot')
    doc.change(short+long.replace('int x,int y', 'string x,int y').replace('return x+y', 'return y')+call+'1,|'+tail)
    doc.expect('choose(int x) as int', count=2)
    cases.append('respect-previous-expression-type')
    doc.change('class Calc\n'+short+long+'end\nfunc main(...) as int\n auto c=Calc()\n return c.choose(2,|'+tail)
    doc.expect('c.'+label, 1, 'int y', count=2)
    cases.append('instance-method')

    text = 'func field(int i,string key) as bool\n return true\nend\n'
    raw = 'func field(int i,bytes key) as bool\n return false\nend\n'
    call = 'func test() as bool\n return field(2, '
    for defs in (text+raw, raw+text):
        for value, kind in (('b"flag"|', 'bytes'), ('|b"flag"', 'bytes'), ('"字段"|', 'string'),
                            ('/* 😀 */ b""| /* trailing */', 'bytes')):
            doc.change(defs+call+value+tail)
            doc.expect(f'field(int i, {kind} key) as bool', 1, kind+' key', count=2)
            cases.append('complete literal '+kind)
    for value in ('|', 'b"x"| + b"y"', 'b"data"|[0]', 'key=b"key"|'):
        doc.change(text+raw+call+value+tail)
        doc.expect('field(int i, string key) as bool', 1, 'string key', count=2)
        cases.append('preserve projection '+value)
    doc.change(text+raw.replace('int i', 'string i')+call+'b"flag"|'+tail)
    doc.expect('field(int i, string key) as bool', 1, 'string key', count=2)
    cases.append('previous argument wins over current literal')
    triple = (text+raw).replace(' key)', ' key,bool bare)')
    doc.change(triple+call+'b"flag"|, true'+tail)
    doc.expect('field(int i, bytes key, bool bare) as bool', 1, 'bytes key', count=2)
    cases.append('complete literal before comma')
    doc.change(text+raw+call+'b"flag"|\nend\n')
    doc.expect('field(int i, string key) as bool', 1, 'string key', count=2)
    cases.append('unclosed call preserves projection')


if __name__ == '__main__':
    run_completion_cases(exercise, 'signature overload', __doc__)
