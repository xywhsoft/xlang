"""Run the YAML, LevelDB and PDFio example from an extracted Windows candidate."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

if __package__:
    from .assemble_extlib_windows_examples import pick_list
else:
    from assemble_extlib_windows_examples import pick_list


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def check(cli, bundle, output, timeout=240):
    source = bundle / 'pick_list.xl'
    if source.read_bytes().replace(b'\r\n', b'\n') != pick_list():
        raise ValueError('Unexpected pick list source')
    root = bundle / 'extlibs'
    clean = {k: v for k, v in os.environ.items() if not k.upper().startswith('XLANG_')}
    runtime = [cli, cli.with_name('xl.dll'), cli.with_name('xlc.dll')]
    inputs = {p.name: sha(p) for p in runtime}
    results = {}
    with tempfile.TemporaryDirectory(prefix='xl-check-pick-') as tmp:
        work = Path(tmp).resolve()
        exe = work / 'pick.exe'
        for name in ('leveldb', 'pdf', 'yaml'):
            for lib in (root / name / 'native').iterdir():
                target = work / lib.name
                if target.exists() and sha(target) != sha(lib):
                    raise ValueError(f'Conflicting native library {lib.name}')
                shutil.copy2(lib, target)

        def invoke(args, env):
            return subprocess.run(args, env=env, cwd=work, check=True, timeout=timeout,
                                  stdout=subprocess.PIPE, encoding='utf-8').stdout.strip()

        clean.update(TMP=str(work), TEMP=str(work))
        jit = dict(clean, XLANG_PACKAGE_PATH=str(root))
        standalone = dict(clean, PATH=str(work))
        invoke([cli, 'check', source], jit)
        invoke([cli, 'build', source, '-o', exe], jit)
        for key, cmd, env in [('jit', [cli, 'run', source], jit), ('aot', [exe], standalone)]:
            result = invoke(cmd, env).splitlines()
            if len(result) != 2 or result[0] != 'Pick 13 backorder 3':
                raise ValueError(f'Unexpected output in {key}')
            path = Path(result[1]).resolve(strict=True)
            if path.parent.parent != work or path.name != 'pick-list.pdf':
                raise ValueError(f'Unexpected output file in {key}')
            if not (path.parent / 'stock/CURRENT').is_file() or not path.read_bytes().startswith(b'%PDF-'):
                raise ValueError(f'Missing LevelDB or PDF output in {key}')
            results[key] = sha(path)
            if output:
                with (output / f'pick-list-{key}.pdf').open('xb') as stream:
                    stream.write(path.read_bytes())
    if inputs != {p.name: sha(p) for p in runtime}:
        raise ValueError('Compiler changed during verification')
    return dict(runtimeSha256=inputs, sourceSha256=sha(source), pdfSha256=results, check=True, jit=True, aot=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cli', type=Path, required=True)
    parser.add_argument('--bundle', type=Path, required=True, help='Directory containing pick_list.xl and extlibs/')
    parser.add_argument('--output', type=Path, help='New directory to retain both PDF files and the receipt')
    parser.add_argument('--timeout', type=int, default=240)
    args = parser.parse_args()
    if os.name != 'nt':
        parser.error('This test uses the standalone Windows package')
    if args.output:
        args.output.mkdir()
    result = check(args.cli.resolve(strict=True), args.bundle.resolve(strict=True), args.output, args.timeout)
    if args.output:
        (args.output / 'receipt.json').write_text(json.dumps(result, indent=2) + '\n', encoding='utf-8')
    print('Pick list passed static checks, JIT and standalone AOT')


if __name__ == '__main__':
    main()
