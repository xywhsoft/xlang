"""Check typed arithmetic verification and fallback on unsaved stdio revisions."""
from __future__ import annotations

import argparse
import json
from pathlib import Path

from check_lsp_automatic_diagnostics import AutomaticClient
from check_lsp_module_semantics import checked, initialize, source
from lsp_profile_inputs import digest


def revisions():
    # Keep the statement and its location stable except where explicitly tested.
    for literal, delta in [('8', False), ('9', True), ('10', False), ('11', True),
                           ('120', False), ('127', True), ('128', False), ('126', False)]:
        yield literal, source(32, literal, True), delta
    yield 'moved', source(32, 125, False), False
    yield 'after move', source(32, 124, False), True
    for literal in (123, 122):
        expr = f'identity(value)+{literal}'
        yield 'nested', source(32, literal, False).replace(expr, f'1+({expr})'), False
    yield 'invalid', source(32, 'missing_operand', False), False
    yield 'restored', source(32, 121, False), False
    yield 'after restore', source(32, 120, False), True


def check(server, folder, imported, sequence=revisions):
    folder.mkdir()
    entry = folder / 'main.xl'
    member = folder / 'dep.xl' if imported else entry
    paths = [entry, member] if imported else [entry]
    for path in paths:
        path.write_bytes(b'// unsaved edits only\n')
    client = AutomaticClient(server, folder / 'absent/xl.exe', folder)
    rows = []
    try:
        initialize(client, entry, paths, folder, background_workspace_symbols=False)
        if imported:
            client.open(entry, 'import dep\nfunc main(...) as int\n return dep.compute(3)\nend\n', 1)
        for version, (name, body, delta) in enumerate(sequence(), 1):
            if not imported:
                body += '\nfunc main(...) as int\n return compute(3)\nend\n'
            (client.open if version == 1 else client.change)(member, body, version)
            result = checked(client, entry, 1 if imported else version)
            work = result['analysis']['lastBuildPersistentIr']
            if name == 'invalid':
                assert not result['ok'] and result['count'] and not work['reused'], work
            else:
                assert result['ok'] and not result['count'] and result['semanticDefinitions'], (name, result)
                assert work['verified'] == int(not delta), (name, work)
                if delta:
                    assert work['reused'] == work['tablesShared'] == 1, work
                    assert work['nodesCopied'] and not work['built'], work
            rows.append(dict(step=name, version=version, diagnostics=result['count'], work=work))
    finally:
        errors = client.stop()
        assert client.process.returncode == 0 and not errors, errors
    return rows


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--server', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    server = args.server.resolve(strict=True)
    output = args.output.resolve()
    output.mkdir(parents=True)
    before = digest(server)
    cases = {name: check(server, output / name, name == 'imported') for name in ('single', 'imported')}
    assert digest(server) == before
    record = dict(status='passed', serverSha256=before, cases=cases)
    (output / 'result.json').write_text(json.dumps(record, indent=2) + '\n', encoding='utf8')
    print('Typed operand verification passed', sum(map(len, cases.values())), 'requests')


if __name__ == '__main__':
    main()
