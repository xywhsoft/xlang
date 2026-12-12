"""Exercise declaration navigation against actual unsaved compiler inputs."""
import argparse
import hashlib
import json
from pathlib import Path

from check_lsp_automatic_diagnostics import AutomaticClient
from check_lsp_type_definition import LIBRARY, SOURCE, location, query


METHOD = 'textDocument/declaration'
SHADOW = ('int 值 = 9\nfunc 计算(int 值) as int\n if true\n  auto 值 = 2\n  assert 值 == 2\n'
          ' end\n return 值\nend\nfunc main(...) as int\n return 计算(值) - 9\nend\n')
OVERLOAD = ('func pick(int x) as int\n return x\nend\nfunc pick(string x) as int\n return 7\nend\n'
            'func main(...) as int\n string 文本 = "😀"; return pick("x")\nend\n')


def reject(client, params, code):
    client.request += 1
    client.send(METHOD, params, client.request)
    reply, _ = client.reply(client.request)
    assert reply['error']['code'] == code, reply


def exercise(client, entry, dep, proof, cases):
    capabilities = {'experimental': {'definitionInputProof': True}} if proof else {}
    reply = client.call('initialize', {'capabilities': capabilities, 'initializationOptions': {
        'automaticDiagnostics': False, 'checkOnSave': False, 'backgroundWorkspaceSymbols': False}})
    assert reply['capabilities']['declarationProvider'] is True, reply
    client.send('initialized', {})
    client.open(entry, SOURCE, 1)
    client.open(dep, LIBRARY, 1)

    def check(params, expected, version=1):
        result = client.call(METHOD, params)
        if proof and expected is not None:
            extra = result.pop('xlang')
            assert extra['schema'] == 1 and extra['document']['version'] == version, extra
            assert 'normalizedSha256' in extra['document'], extra
        assert result == expected, (params, result, expected)

    member = query(entry, SOURCE, 'value\r\n')
    field = location(dep, LIBRARY, 'value')
    check(member, field)
    assert client.call(METHOD, member) == client.call('textDocument/definition', member)
    nominal = client.call('textDocument/typeDefinition', member)
    assert nominal['range'] == location(dep, LIBRARY, 'Marker')['range'] and nominal['uri'] == dep.as_uri()
    check(query(entry, SOURCE, 'box.value'), location(entry, SOURCE, 'box'))
    check(query(entry, SOURCE, '😀盒::'), location(dep, LIBRARY, '😀盒'))
    check(query(entry, SOURCE, '7\r\n'), None)
    cases.append('cold-member-local-generic-and-distinct-type-target')

    bound = client.call('xlang/check', {'textDocument': {'uri': entry.as_uri()}, 'version': 1})
    assert bound['ok'] and bound['semanticDefinitions'], bound
    checked = {**member, 'version': 1, 'checkId': bound['checkId']}
    check(checked, field)
    reject(client, {**member, 'version': 0}, -32602)
    split = query(entry, SOURCE, '😀盒::')
    split['position']['character'] += 1
    reject(client, split, -32602)
    shifted = '\ufeff\r\n\r\n' + LIBRARY[1:]
    client.change(dep, shifted, 2)
    reject(client, checked, -32801)
    check(member, location(dep, shifted, 'value'), 2)
    client.change(dep, shifted.replace('class Marker', 'class Renamed'), 3)
    check(member, None)
    client.change(dep, LIBRARY, 4)
    check(member, field, 4)
    cases.append('invalid-utf16-stale-check-dependency-shift-break-and-recovery')

    client.change(entry, SHADOW, 2)
    for use, target in [('值 ==', '值 = 2'), ('值\n', '值) as'), ('值) -', '值 = 9')]:
        check(query(entry, SHADOW, use), location(entry, SHADOW, '值', SHADOW.index(target)), 2)
    cases.append('shadowed-local-parameter-global')
    client.change(entry, OVERLOAD, 3)
    selected = query(entry, OVERLOAD, 'pick("x")')
    for _ in range(8):
        check(selected, location(entry, OVERLOAD, 'pick', OVERLOAD.index('pick(string')), 3)
    cases.append('overload-after-astral-character-and-warm-reads')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--server', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    server = args.server.resolve(strict=True)
    out = args.output.resolve()
    root = out / '声明😀'
    root.mkdir(parents=True)
    entry, dep = root / '入口.xl', root / 'dep.xl'
    for path in (entry, dep):
        path.write_bytes(b'// editor overlay\n')
    protected = {p: hashlib.sha256(p.read_bytes()).digest() for p in (entry, dep, server)}
    cases, transcripts = {}, {}
    report = {'status': 'failed', 'cases': cases}
    try:
        for mode in ('standard', 'proof', 'cli'):
            client = AutomaticClient(server, root / 'absent/xl.exe', root)
            cases[mode] = []
            try:
                if mode == 'cli':
                    reply = client.call('initialize', {'capabilities': {}, 'initializationOptions': {
                        'diagnosticsBackend': 'cli', 'automaticDiagnostics': False}})
                    assert not reply['capabilities'].get('declarationProvider'), reply
                    client.send('initialized', {})
                    reject(client, query(entry, SOURCE, 'box.value'), -32601)
                    cases[mode].append('unsupported-backend-does-not-advertise')
                else:
                    exercise(client, entry, dep, mode == 'proof', cases[mode])
            finally:
                stderr = client.stop()
                transcripts[mode] = client.transcript
                assert client.process.returncode == 0 and not stderr, stderr
        assert all(hashlib.sha256(p.read_bytes()).digest() == h for p, h in protected.items())
        report['status'] = 'passed'
    finally:
        for name, value in [('transcripts', transcripts), ('result', report)]:
            (out / (name + '.json')).write_text(json.dumps(value, indent=2, ensure_ascii=False), encoding='utf8')
    print('PASS declaration navigation', sum(map(len, cases.values())), 'scenarios')


if __name__ == '__main__':
    main()
