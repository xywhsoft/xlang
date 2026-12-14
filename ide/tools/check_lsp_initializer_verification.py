"""Check local integer initializer reuse and full-verifier fallback over stdio."""
import argparse
import json
from pathlib import Path

from check_lsp_operand_verification import check
from check_lsp_module_semantics import source
from lsp_profile_inputs import digest


def revisions():
    def body(decl, tail=1, *, shifted=True):
        original = source(32, tail, shifted)
        return original.replace(' int local = value+0\r\n', ' int local = value+0\r\n ' + decl + '\r\n', 1)

    for literal, expected in (('7', False), ('8', True), ('9', True), ('10', False),
                              ('11', True), ('120', False), ('127', True), ('128', False),
                              ('125', False), ('123', True)):
        yield 'local ' + literal, body('int seed = ' + literal), expected
    yield 'mixed-local-and-return', body('int seed = 122', 2), True
    yield 'moved', body('int seed = 121', 3, shifted=False), False
    yield 'stable-after-move', body('int seed = 120', 4, shifted=False), True
    yield 'invalid', body('int seed = unknownInitializer'), False
    yield 'restored', body('int seed = 5'), False
    yield 'after-restore', body('int seed = 6'), True
    for template in ('int seed = -{}', 'float seed = {}', 'const int seed = {}',
                     'int seed = identity({})', 'int seed = value+{}',
                     'if value>0 then\r\n  int seed = {}\r\n end'):
        for value in (1, 2):
            decl = template.format(value)
            yield decl, body(decl), False
    yield 'two-local-base', body('int 宽度 = 1\r\n int 高度 = 2'), False
    yield 'two-local', body('int 宽度 = 3\r\n int 高度 = 4'), True
    yield 'one-relocated', body('int 宽度 = 5\r\n int 高度 = 10'), False
    yield 'unchanged-shape', body('int 宽度 = 6\r\n int 高度 = 11'), True


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--server', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    server = args.server.resolve(strict=True)
    output = args.output.resolve()
    output.mkdir(parents=True)
    before = digest(server)
    cases = {name: check(server, output / name, name == 'imported', revisions)
             for name in ('single', 'imported')}
    assert digest(server) == before
    record = dict(status='passed', serverSha256=before, cases=cases)
    (output / 'result.json').write_text(json.dumps(record, indent=2) + '\n', encoding='utf8')
    print('Local initializer verification passed', sum(map(len, cases.values())), 'requests')


if __name__ == '__main__':
    main()
