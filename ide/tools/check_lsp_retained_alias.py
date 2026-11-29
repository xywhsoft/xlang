"""Exercise alias rejection and recovery on an already-open stdio input set."""

import argparse
import json
import os
from pathlib import Path

from benchmark_lsp_analysis import sha
from check_language_definitions import position
from check_lsp_automatic_diagnostics import AutomaticClient
from check_lsp_module_semantics import initialize
from lsp_profile_inputs import runtime_programs


def exercise(client, output, responses):
    entry = output / 'main-éditeur.xl'
    other = output / 'other.xl'
    third = output / 'new-input.xl'
    body = ('func collect(int value) as int\n return value\nend\n'
            'func main(...) as int\n int lookup = collect(2)\n return lookup\nend\n')
    other_body = '// 独立文件\n'
    entry.write_text(body, encoding='utf8', newline='\n')
    other.write_text(other_body, encoding='utf8', newline='\n')
    initialize(client, entry, [entry, other], output, background_workspace_symbols=False)
    client.open(entry, body)
    opened = client.call('xlang/inputState')
    assert opened['documents'] == 1, opened

    # A second URI spelling and a real hard link must both be refused without
    # changing the identity, generation or versions already visible to clients.
    client.open(output / (entry.stem.upper() + entry.suffix), body)
    assert client.call('xlang/inputState') == opened
    other.unlink()
    os.link(entry, other)
    client.open(other, other_body)
    assert client.call('xlang/inputState') == opened
    other.unlink()
    other.write_text(other_body, encoding='utf8', newline='\n')
    virtual = output / 'fantôme.xl'
    client.open(virtual, other_body)
    virtual_state = client.call('xlang/inputState')
    assert virtual_state['documents'] == 2 and not virtual.exists()
    client.open(output / (virtual.stem.upper() + virtual.suffix), other_body)
    assert client.call('xlang/inputState') == virtual_state
    client.send('textDocument/didClose', dict(textDocument=dict(uri=virtual.as_uri())))
    assert client.call('xlang/inputState')['documents'] == 1
    client.open(other, other_body)
    assert client.call('xlang/inputState')['documents'] == 2
    methods = {
        'textDocument/completion': position(body, body.index('return lookup') + len('return loo')),
        'textDocument/signatureHelp': position(body, body.index('collect(2)') + len('collect(')),
        'xlang/check': None,
    }
    for phase in ('distinct', 'alias', 'recovered'):
        if phase == 'alias':
            other.unlink()
            os.link(entry, other)
            assert other.samefile(entry)
            # A distinct new file can open even when two prior input paths
            # have since become aliases. Snapshot analysis still rejects them.
            third.write_text(other_body, encoding='utf8', newline='\n')
            client.open(third, other_body)
            assert client.call('xlang/inputState')['documents'] == 3
        elif phase == 'recovered':
            other.unlink()
            other.write_text(other_body, encoding='utf8', newline='\n')
            assert not other.samefile(entry)
        for method, cursor in methods.items():
            params = dict(textDocument=dict(uri=entry.as_uri()), version=1)
            if cursor:
                params['position'] = cursor
            client.request += 1
            client.send(method, params, client.request)
            reply, _ = client.reply(client.request)
            responses.append(dict(phase=phase, method=method, reply=reply))
            if phase == 'alias':
                error = reply.get('error', {})
                assert error.get('code') == -32603 and 'source paths' in error['message'], reply
            else:
                assert 'error' not in reply and reply.get('result') is not None, reply
                result = reply['result']
                assert result['version'] == 1, reply
                if method == 'textDocument/completion':
                    assert [item['label'] for item in result['items']] == ['lookup'], reply
                elif method == 'textDocument/signatureHelp':
                    assert [item['label'] for item in result['signatures']] == ['collect(int value) as int'], reply
                else:
                    assert result['ok'] and not result['diagnostics'], reply


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('server', 'runtime-root', 'output'):
        parser.add_argument('--' + name, type=Path, required=True)
    args = parser.parse_args()
    runtime = args.runtime_root.resolve(strict=True)
    server = args.server.resolve(strict=True)
    output = args.output.resolve()
    if output.is_relative_to(runtime):
        parser.error('write validation evidence outside the runtime directory')
    output.mkdir(parents=True)
    source = dict(path=str(server), sha256=sha(server))
    report = dict(status='failed', server=source, responses=[])
    try:
        with runtime_programs({'server': source}, None if server.parent == runtime else runtime) as program:
            compiler = runtime / ('xl.exe' if os.name == 'nt' else 'xl')
            client = AutomaticClient(Path(program['server']['path']), compiler, output)
            try:
                exercise(client, output, report['responses'])
            finally:
                stderr = client.stop()
                (output / 'stderr.log').write_text(stderr, encoding='utf8')
                assert client.process.returncode == 0, stderr
        assert sha(server) == source['sha256']
        report['status'] = 'passed'
    finally:
        (output / 'result.json').write_text(json.dumps(report, ensure_ascii=False, indent=2) + '\n', encoding='utf8')
    print('PASS retained input alias, rejection and recovery for completion, signature help and check')


if __name__ == '__main__':
    main()
