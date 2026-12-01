"""Check currency literals, diagnostics and typed local completion over native stdio."""

import argparse
import json
from pathlib import Path

from check_language_definitions import position
from check_lsp_automatic_diagnostics import AutomaticClient
from check_lsp_module_semantics import checked, initialize
from lsp_profile_inputs import digest


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--server', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    server, output = args.server.resolve(strict=True), args.output.resolve()
    output.mkdir(parents=True, exist_ok=False)
    entry = output / 'main.xl'
    source = (
        'func total(currency value) as currency\n'
        '    return value+$0.0001\nend\n'
        'func main(...) as int\n'
        '    currency value = total($12.3456)\n'
        '    return currency.toInt(value, CurrencyRound.halfEven)\nend\n'
    )
    entry.write_bytes(source.encode('utf-8'))
    protected = {str(path): digest(path) for path in (server, entry)}
    report = dict(status='failed', protected=protected, cases=[])
    client = AutomaticClient(server, output / 'absent/xl.exe', output)
    try:
        initialize(client, entry, [entry], output, background_workspace_symbols=False)
        client.open(entry, source)
        edits = (source, source.replace('$12.3456', '$12.3457'), source.replace('$12.3456', '$12.34567'), source)
        for version, text in enumerate(edits, 1):
            if version > 1:
                client.change(entry, text, version)
            response = checked(client, entry, version)
            report['cases'].append(dict(version=version, result=response))
            assert response['ok'] is (version != 3), response
            if version == 3:
                start = position(text, text.index('$12.34567'))
                assert any(row['range']['start'] == start and row['severity'] == 1 and
                           'currency' in row['message'].casefold() for row in response['diagnostics']), response
            else:
                assert response['count'] == 0 and response['phase'] == 'checked', response

        partial = ('func main(...) as int\n    currency amount=$12.5\n'
                   '    auto result=amou\n    return 0\nend\n')
        client.change(entry, partial, 5)
        start = partial.index('=amou') + 1
        replacement = dict(start=position(partial, start), end=position(partial, start + len('amou')))
        response = client.call('textDocument/completion',
                               dict(textDocument=dict(uri=entry.as_uri()), position=replacement['end']))
        report['cases'].append(dict(version=5, result=response))
        assert response['available'] and response['version'] == 5, response
        item, = (row for row in response['items'] if row['label'] == 'amount')
        declaration = partial.index('amount')
        assert item['detail'] == 'currency' and item['textEdit'] == dict(newText='amount', range=replacement), item
        assert item['data']['declaration'] == dict(uri=entry.as_uri(), range=dict(
            start=position(partial, declaration), end=position(partial, declaration + len('amount')))), item

        partial = source.replace('toInt(value, CurrencyRound.halfEven)', 'to')
        client.change(entry, partial, 6)
        start = partial.index('currency.to') + len('currency.')
        replacement = dict(start=position(partial, start), end=position(partial, start + len('to')))
        response = client.call('textDocument/completion',
                               dict(textDocument=dict(uri=entry.as_uri()), position=replacement['end']))
        report['cases'].append(dict(version=6, result=response))
        assert response['available'] and response['version'] == 6, response
        item, = response['items']
        assert item['label'] == 'toInt' and item['detail'] == 'func(currency,CurrencyRound) as int', item
        assert item['textEdit'] == dict(newText='toInt', range=replacement), item

        assert all(digest(path) == expected for path, expected in protected.items())
        report['status'] = 'passed'
    finally:
        stderr = client.stop()
        report['exit'] = client.process.returncode
        if stderr or report['exit'] != 0:
            report['status'] = 'failed'
        (output / 'stderr.log').write_text(stderr, encoding='utf-8')
        (output / 'transcript.json').write_text(json.dumps(client.transcript, ensure_ascii=False) + '\n', encoding='utf-8')
        (output / 'result.json').write_text(json.dumps(report, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
        assert not stderr and report['exit'] == 0, report
    print(f"PASS {len(report['cases'])} native currency scenarios")


if __name__ == '__main__':
    main()
