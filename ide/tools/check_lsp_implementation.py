"""Check source implementations and their input guards over real LSP stdio."""
import argparse
import hashlib
import json
from pathlib import Path

from check_language_definitions import position
from check_lsp_automatic_diagnostics import AutomaticClient
from check_lsp_module_semantics import checked, initialize
from check_lsp_type_definition import location


METHOD = 'textDocument/implementation'
LIBRARY = ('\ufeffexport protocol Reader\n func 读取😀() as int\nend\n'
           'export class Base\n virtual func 读取😀() as int\n return 1\n end\nend\n'
           'export class Derived extends Base\n override func 读取😀() as int\n return 2\n end\nend\n'
           'export class Leaf extends Derived\nend\n'
           'export class Deep extends Derived\n override func 读取😀() as int\n return 3\n end\nend\n'
           'export class Sibling extends Base\n override func 读取😀() as int\n return 4\n end\nend\n'
           'export class Plain\n func 读取😀() as int\n return 5\n end\nend\n'
           'export class Wrong\n func 读取😀(int value) as int\n return value\n end\nend\n').replace('\n', '\r\n')
ENTRY = ('import dep\nfunc through(dep.Reader value) as int\n return value.读取😀()\nend\n'
         'func main(...) as int\n auto item=dep.Derived()\n '
         'return through(item)+through(dep.Leaf())+through(dep.Deep())'
         '+through(dep.Sibling())+through(dep.Plain())+through(dep.Base())+dep.Wrong().读取😀(7)\nend\n')


def params(path, text, needle, offset=0, **extra):
    return dict(textDocument=dict(uri=path.as_uri()), position=position(text, text.index(needle) + offset), **extra)


def expect_error(client, request, code):
    client.request += 1
    client.send(METHOD, request, client.request)
    reply, _ = client.reply(client.request)
    assert reply.get('error', {}).get('code') == code, reply


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--server', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--proof', action='store_true')
    args = parser.parse_args()
    out = args.output.resolve()
    root = out / '实现😀'
    root.mkdir(parents=True, exist_ok=False)
    entry, dep = root / '入口😀.xl', root / 'dep.xl'
    entry.write_bytes(ENTRY.encode('utf8'))
    dep.write_bytes(LIBRARY.encode('utf8'))
    cases = []
    report = dict(status='failed', cases=cases, proof=args.proof)
    client = AutomaticClient(args.server.resolve(strict=True), root / 'no-executor/xl.exe', root)
    try:
        started = initialize(client, entry, (entry, dep), root, background_workspace_symbols=False,
                             experimental={'implementationInputProof': True} if args.proof else None)
        assert started['capabilities'].get('implementationProvider') is True, started
        if args.proof:
            assert started['capabilities']['experimental']['implementationInputProof'] is True, started
        report['serverInfo'] = started['serverInfo']
        client.open(entry, ENTRY)
        client.open(dep, LIBRARY)
        dep_version, dep_text = 1, LIBRARY

        def class_location(text, name):
            return location(dep, text, name, text.index('class ' + name) + len('class '))

        def method_location(text, owner):
            start = text.index('读取😀', text.index('class ' + owner))
            return location(dep, text, '读取😀', start)

        def check(request, expected):
            actual = client.call(METHOD, request)
            if expected is None:
                assert actual is None, (request, actual)
            else:
                assert isinstance(actual, list), (request, actual)
                if args.proof:
                    normalized = dep_text.replace('\r\n', '\n')
                    if dep_version is None:
                        normalized = normalized.removeprefix('\ufeff')
                    for row in actual:
                        proof = row.pop('xlang')
                        assert set(proof) == {'schema', 'document'} and proof['schema'] == 1, proof
                        doc = proof['document']
                        assert Path(doc['path']) == dep, doc
                        raw = normalized.encode('utf8')
                        assert doc['normalizedSize'] == len(raw) and doc['normalizedSha256'] == hashlib.sha256(raw).hexdigest(), doc
                        if dep_version is None:
                            assert doc['origin'] == 'disk' and 'version' not in doc, doc
                            raw = dep.read_bytes()
                            assert doc['input']['rawSize'] == len(raw) and doc['input']['rawSha256'] == hashlib.sha256(raw).hexdigest(), doc
                        else:
                            assert doc['origin'] == 'overlay' and doc['version'] == dep_version and 'input' not in doc, doc
                key = lambda row: (row['uri'], row['range']['start']['line'], row['range']['start']['character'])
                assert sorted(actual, key=key) == sorted(expected, key=key), (request, actual, expected)

        used = params(entry, ENTRY, 'value.读取😀()', len('value.'))
        protocol_classes = ('Base', 'Derived', 'Leaf', 'Deep', 'Sibling', 'Plain')
        protocol_methods = ('Base', 'Derived', 'Deep', 'Sibling', 'Plain')
        check(params(entry, ENTRY, 'Reader value'), [class_location(LIBRARY, name) for name in protocol_classes])
        check(used, [method_location(LIBRARY, name) for name in protocol_methods])
        check(params(dep, LIBRARY, '读取😀() as int'), [method_location(LIBRARY, name) for name in protocol_methods])
        cases.append('verified-protocol-witnesses-and-inherited-body-deduplication')

        check(params(dep, LIBRARY, 'Base\r\n'), [class_location(LIBRARY, name) for name in ('Derived', 'Leaf', 'Deep', 'Sibling')])
        check(params(dep, LIBRARY, 'Derived extends'), [class_location(LIBRARY, name) for name in ('Leaf', 'Deep')])
        check(params(dep, LIBRARY, 'virtual func 读取', len('virtual func ')),
              [method_location(LIBRARY, name) for name in ('Base', 'Derived', 'Deep', 'Sibling')])
        check(params(dep, LIBRARY, 'override func 读取', len('override func ')),
              [method_location(LIBRARY, name) for name in ('Derived', 'Deep')])
        check(params(entry, ENTRY, '读取😀(7)'), None)
        check(params(entry, ENTRY, 'item=dep'), None)
        cases.append('transitive-classes-and-override-branch')

        bound = checked(client, entry, 1)
        assert bound['ok'] and bound['semanticDefinitions'], bound
        check({**used, 'checkId': bound['checkId'], 'version': 1}, [method_location(LIBRARY, name) for name in protocol_methods])
        split = params(entry, ENTRY, '读取😀()', len('读取'))
        split['position']['character'] += 1
        expect_error(client, split, -32602)
        expect_error(client, {**used, 'version': 0}, -32602)
        cases.append('check-binding-version-and-utf16-boundary')

        updated = '\ufeff\r\n\r\n' + LIBRARY[1:]
        client.change(dep, updated, 2)
        dep_version, dep_text = 2, updated
        expect_error(client, {**used, 'checkId': bound['checkId']}, -32801)
        check(used, [method_location(updated, name) for name in protocol_methods])
        client.send('textDocument/didClose', dict(textDocument=dict(uri=dep.as_uri())))
        dep_version, dep_text = None, LIBRARY
        check(used, [method_location(LIBRARY, name) for name in protocol_methods])
        cases.append('unsaved-source-relocation-and-return-to-disk')

        client.open(dep, LIBRARY.replace('return 2', 'return missing'), 1)
        check(used, None)
        client.change(dep, LIBRARY, 2)
        dep_version, dep_text = 2, LIBRARY
        check(used, [method_location(LIBRARY, name) for name in protocol_methods])
        cases.append('incomplete-compilation-and-recovery')
        report['status'] = 'passed'
    finally:
        stderr = client.stop()
        (out / 'transcript.json').write_text(json.dumps(client.transcript, ensure_ascii=False, indent=2), encoding='utf8')
        (out / 'result.json').write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding='utf8')
        assert client.process.returncode == 0 and not stderr, stderr
    print('PASS implementations', len(cases), 'scenarios', flush=True)


if __name__ == '__main__':
    main()
