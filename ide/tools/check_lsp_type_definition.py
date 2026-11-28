"""Check native type-definition locations and source guards over stdio."""
import argparse
import hashlib
import json
from pathlib import Path
from time import perf_counter

from check_language_definitions import position
from check_lsp_automatic_diagnostics import AutomaticClient


LIBRARY = ('\ufeffexport class 😀盒<T>\r\n T value\r\n create(T value)\r\n'
           ' self.value=value\r\n end\r\nend\r\nexport class Marker\r\nend\r\n')
SOURCE = ('\ufeffimport dep\r\nclass Marker\r\nend\r\nfunc main(...) as int\r\n'
          ' auto box=dep.😀盒::<dep.Marker>(dep.Marker())\r\n'
          ' dep.Marker explicit=box.value\r\n auto inferred=box.value\r\n'
          ' auto local=Marker()\r\n int scalar=7\r\n return scalar\r\nend\r\n')
METHOD = 'textDocument/typeDefinition'


def location(path, text, name, start=None):
    if start is None:
        start = text.index(name)
    return {'uri': path.as_uri(), 'range': {
        'start': position(text, start), 'end': position(text, start + len(name))}}


def query(path, text, needle, offset=0, **extra):
    return {'textDocument': {'uri': path.as_uri()},
            'position': position(text, text.index(needle) + offset), **extra}


def initialize(client, capabilities):
    client.send('initialize', {'capabilities': capabilities, 'initializationOptions': {
        'automaticDiagnostics': False, 'checkOnSave': False, 'backgroundWorkspaceSymbols': False}}, 1)
    reply, _ = client.reply(1)
    assert reply['result']['capabilities']['typeDefinitionProvider'] is True, reply
    client.send('initialized', {})


def expect_error(client, params, code):
    client.request += 1
    client.send(METHOD, params, client.request)
    reply, _ = client.reply(client.request)
    assert reply['error']['code'] == code, reply


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--server', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    server = args.server.resolve(strict=True)
    out = args.output.resolve()
    root = out / '类型😀'
    root.mkdir(parents=True, exist_ok=False)
    entry, dep = root / '入口😀.xl', root / 'dep.xl'
    entry.write_bytes(b'// editor overlay\n')
    dep.write_bytes(b'// editor overlay\n')
    protected = {p: hashlib.sha256(p.read_bytes()).digest() for p in (entry, dep, server)}
    cases, transcripts, samples = [], {}, []
    report = {'status': 'failed', 'cases': cases, 'warmMs': samples}

    try:
        for proof in (False, True):
            client = AutomaticClient(server, out / 'absent/xl.exe', root)
            try:
                capabilities = {'textDocument': {'typeDefinition': {'linkSupport': True}}}
                if proof:
                    capabilities['experimental'] = {'definitionInputProof': True}
                initialize(client, capabilities)
                client.open(entry, SOURCE, 1)
                client.open(dep, LIBRARY, 1)

                def check(params, wanted, version=1):
                    actual = client.call(METHOD, params)
                    if proof and wanted is not None:
                        envelope = actual.pop('xlang')
                        assert envelope['schema'] == 1, envelope
                        assert envelope['document']['version'] == version, envelope
                        assert 'normalizedSha256' in envelope['document'], envelope
                    assert actual == wanted, (params, actual, wanted)

                marker = location(dep, LIBRARY, 'Marker')
                box = location(dep, LIBRARY, '😀盒')
                check(query(entry, SOURCE, 'inferred='), marker)
                check(query(entry, SOURCE, 'box=dep'), box)
                check(query(entry, SOURCE, 'box.value'), box)
                check(query(entry, SOURCE, 'value\r\n'), marker)
                check(query(entry, SOURCE, 'Marker explicit'), marker)
                check(query(entry, SOURCE, 'Marker>'), marker)
                check(query(entry, SOURCE, '😀盒::'), box)
                check(query(entry, SOURCE, 'local=Marker'), location(entry, SOURCE, 'Marker'))
                check(query(dep, LIBRARY, 'T value', offset=2), location(dep, LIBRARY, 'T', LIBRARY.index('<T>') + 1))
                check(query(entry, SOURCE, 'scalar=7'), None)
                check(query(entry, SOURCE, ' int scalar'), None)
                cases.append({'proof': proof, 'scenario': 'cold-and-warm-nominal-generic-member-and-builtin'})

                value = query(entry, SOURCE, 'value\r\n')
                actual = client.call('textDocument/definition', value)
                if proof:
                    actual.pop('xlang')
                assert actual == location(dep, LIBRARY, 'value'), actual
                bound = client.call('xlang/check', {'textDocument': {'uri': entry.as_uri()}, 'version': 1})
                assert bound['ok'] and bound['semanticDefinitions'], bound
                check({**value, 'checkId': bound['checkId'], 'version': 1}, marker)
                expect_error(client, {**value, 'version': 0}, -32602)
                split = query(entry, SOURCE, '😀盒::')
                split['position']['character'] += 1
                expect_error(client, split, -32602)
                expect_error(client, {**value, 'position': {'line': 1000, 'character': 0}}, -32602)
                cases.append({'proof': proof, 'scenario': 'symbol-jump-binding-and-utf16'})

                for _ in range(24):
                    begin = perf_counter()
                    check(value, marker)
                    samples.append((perf_counter() - begin) * 1000)

                shifted = '\ufeff\r\n\r\n' + LIBRARY[1:]
                client.change(dep, shifted, 2)
                expect_error(client, {**value, 'checkId': bound['checkId']}, -32801)
                check(value, location(dep, shifted, 'Marker'), version=2)
                client.change(dep, shifted.replace('class Marker', 'class Renamed'), 3)
                check(value, None)
                client.change(dep, LIBRARY, 4)
                check(value, marker, version=4)
                cases.append({'proof': proof, 'scenario': 'dependency-overlay-shift-break-and-restore'})
            finally:
                stderr = client.stop()
                transcripts[str(proof)] = client.transcript
                assert client.process.returncode == 0 and not stderr, stderr
        assert all(hashlib.sha256(p.read_bytes()).digest() == digest for p, digest in protected.items())
        assert len(cases) == 6 and len(samples) == 48
        report['status'] = 'passed'
    finally:
        (out / 'transcripts.json').write_text(json.dumps(transcripts, indent=2, ensure_ascii=False), encoding='utf8')
        (out / 'result.json').write_text(json.dumps(report, indent=2, ensure_ascii=False), encoding='utf8')
    print('PASS type definitions', len(cases), 'scenarios,', len(samples), 'warm queries', flush=True)


if __name__ == '__main__':
    main()
