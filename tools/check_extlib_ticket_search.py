"""Verify the offline BSON, Jieba and RocksDB search example on Windows."""

import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

if __package__:
    from .assemble_extlib_windows_examples import ticket_search
    from .check_extlib_pick_list import sha
else:
    from assemble_extlib_windows_examples import ticket_search
    from check_extlib_pick_list import sha


def check(cli, bundle, timeout):
    source = bundle / 'ticket_search.xl'
    if source.read_bytes().replace(b'\r\n', b'\n') != ticket_search():
        raise ValueError('Unexpected ticket search source')
    root = bundle / 'extlibs'
    resources = root / 'jieba' / 'resources'
    runtime = [cli, cli.with_name('xl.dll'), cli.with_name('xlc.dll')]
    inputs = {p.name: sha(p) for p in runtime}
    cases = [
        (None, ['0042 南京市 长江大桥 路面维修', '0044 长江大桥 桥面检查 长江大桥']),
        ('南京市', ['0042 南京市 长江大桥 路面维修', '0043 南京市 仓库照明']),
        ('隧道', ['没有匹配的工单']),
    ]
    with tempfile.TemporaryDirectory(prefix='xl-check-tickets-') as tmp:
        work = Path(tmp).resolve()
        exe = work / 'tickets.exe'
        native = {}
        for name in ('jieba', 'mongodb', 'rocksdb'):
            for lib in (root / name / 'native').iterdir():
                target = work / lib.name
                if target.exists() and sha(target) != sha(lib):
                    raise ValueError(f'Conflicting native library {lib.name}')
                shutil.copy2(lib, target)
                native[lib.name] = sha(target)
        dictionary = work / 'resources'
        shutil.copytree(resources, dictionary)
        clean = {k: v for k, v in os.environ.items() if not k.upper().startswith('XLANG_')}
        clean.update(TMP=str(work), TEMP=str(work), TEST_TMPDIR=str(work))
        jit = dict(clean, XLANG_PACKAGE_PATH=str(root))
        standalone = dict(clean, PATH=str(work), XLANG_JIEBA_DICT=str(dictionary))

        def invoke(command, env):
            return subprocess.run(command, cwd=work, env=env, timeout=timeout, check=True,
                                  stdout=subprocess.PIPE, encoding='utf-8').stdout.splitlines()

        invoke([cli, 'check', source], jit)
        invoke([cli, 'build', source, '-o', exe], jit)
        for term, expected in cases:
            for mode, command, env in [('jit', [cli, 'run', source], jit), ('aot', [exe], standalone)]:
                actual = invoke(command, env if term is None else dict(env, XLANG_TICKET_TERM=term))
                if actual != expected:
                    raise ValueError(f'Unexpected {mode} ticket results for {term!r}: {actual}')
                if any(work.glob('xl-ticket-*')):
                    raise ValueError(f'Unreleased ticket index after {mode}')
        dictionaries = {p.relative_to(dictionary).as_posix(): sha(p) for p in dictionary.rglob('*') if p.is_file()}
    if inputs != {p.name: sha(p) for p in runtime}:
        raise ValueError('Compiler changed during verification')
    return dict(runtimeSha256=inputs, sourceSha256=sha(source), nativeSha256=native,
                dictionarySha256=dictionaries, cases=cases, check=True, jit=True, aot=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cli', type=Path, required=True)
    parser.add_argument('--bundle', type=Path, required=True)
    parser.add_argument('--receipt', type=Path)
    parser.add_argument('--timeout', type=int, default=300)
    args = parser.parse_args()
    if os.name != 'nt' or args.timeout < 1:
        parser.error('Use Windows and a positive timeout')
    result = check(args.cli.resolve(strict=True), args.bundle.resolve(strict=True), args.timeout)
    if args.receipt:
        with args.receipt.open('x', encoding='utf-8', newline='\n') as stream:
            json.dump(result, stream, ensure_ascii=False, indent=2)
            stream.write('\n')
    print('Ticket search passed static checks, JIT and standalone AOT for three queries')


if __name__ == '__main__':
    main()
