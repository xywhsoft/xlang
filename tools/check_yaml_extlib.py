"""Qualify a staged YAML package with C, xlang JIT and source-free AOT consumers."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import platform
import re
import shutil
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[1]


def sha256(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def run(command, cwd, env, expected=None):
    process = subprocess.run([str(arg) for arg in command], cwd=cwd, env=env,
                             encoding='utf-8', errors='replace', capture_output=True,
                             timeout=60)
    if process.returncode or (expected is not None and process.stdout.strip() != expected):
        raise RuntimeError(f'{command} exited {process.returncode}\n{process.stdout}{process.stderr}')
    return process.stdout.strip()


def check_stream_constants(package, headers, work, compiler, env):
    prefixes = {'EVENT_': 'FYET_', 'TOKEN_': 'FYTT_', 'STYLE_': 'FYNS_', 'SCALAR_STYLE_': 'FYSS_',
                'COLLECTION_STYLE_': 'FYCS_', 'PARSE_': 'FYPCF_', 'WRITE_': 'fyewt_',
                'EMIT_': 'FYECF_', 'EXTRA_': 'FYEXCF_'}
    checks = []
    for unit in ('options', 'stream'):
        source = (package / f'src/{unit}.xl').read_text(encoding='utf-8')
        for line in source.splitlines():
            if not line.startswith('export const '):
                continue
            match = re.fullmatch(r'export const (?:c_u?int|int) (\w+) = (-?\d+|0x[\da-f]+)', line)
            if not match:
                raise ValueError(f'Unverified constant declaration {line}')
            name, value = match.groups()
            key = next(prefix for prefix in prefixes if name.startswith(prefix))
            suffix = name.removeprefix(key)
            symbol = prefixes[key] + (suffix.lower() if key == 'WRITE_' else suffix)
            if name == 'PARSE_COMMENTS':
                symbol = 'FYPCF_PARSE_COMMENTS'
            checks.append(f'_Static_assert({symbol} == ({value}), "{name}");')
    if len(checks) != 160:
        raise ValueError(f'Expected 160 stream constants, found {len(checks)}')
    probe = work / 'stream_constants.c'
    probe.write_text('#include <libfyaml.h>\n' + '\n'.join(checks) + '\n', encoding='ascii')
    run([*compiler, '-isystem', headers, '-fsyntax-only', probe], work, env)
    return len(checks)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cli', type=Path, required=True)
    parser.add_argument('--package-root', type=Path, required=True)
    parser.add_argument('--native-work', type=Path, help='Run bridge allocation faults against this upstream build')
    parser.add_argument('--receipt', type=Path)
    args = parser.parse_args()
    cli = args.cli.resolve(strict=True)
    package_root = args.package_root.resolve(strict=True)
    package = package_root / 'yaml'
    manifest_path = package / 'xlang.package.json'
    manifest = json.loads(manifest_path.read_text(encoding='utf-8'))
    binary = package / manifest['loadlibs'][0]
    digest = sha256(binary)
    if manifest['native']['sha256'] != digest:
        raise ValueError('YAML native artifact does not match its manifest')
    windows = platform.system() == 'Windows'
    executable_suffix = '.exe' if windows else ''
    runtime_names = ('xl.dll', 'xlc.dll') if windows else ('libxl.so', 'libxlc.so')
    source_root = ROOT / 'lib/bindings/yaml'
    expected = {'test/boundaries.xl': 'YAML boundaries ok', 'test/stream.xl': 'YAML stream ok',
                'test/edit.xl': 'YAML editing ok', 'test/metadata.xl': 'YAML metadata ok',
                'test/io_lifetime.xl': 'YAML I/O lifetime ok', 'test/io_failures.xl': 'YAML I/O failures ok'}
    cases = [('examples/document.xl', 'YAML document ok'), ('examples/callbacks.xl', 'YAML callbacks ok')]
    cases.extend((case, expected[case]) for case in manifest['coverage']['tests'])
    inputs = [cli, *(cli.with_name(name) for name in runtime_names), manifest_path, binary,
              *(package / source for source in manifest['artifact']['xlSources']),
              *sorted(path for path in (package / 'include').glob('**/*') if path.is_file()),
              *(package / case for case, _ in cases), source_root / 'test/native.c']
    if args.native_work:
        upstream = args.native_work.resolve(strict=True)
        archive = upstream / f"libfyaml-{manifest['native']['platform']}/libfyaml_static.a"
        headers = upstream / f"libfyaml-{manifest['native']['version']}/include"
        inputs += [archive, source_root / 'native/yaml_binding.c', source_root / 'native/yaml_stream.c',
                   source_root / 'native/yaml_binding.h', source_root / 'include/yaml_stream_abi.h',
                   source_root / 'include/yaml_io_abi.h', source_root / 'test/allocation_failures.c',
                   cli.parent / 'include/__xl_runtime/xrt_decl.h', headers / 'libfyaml/libfyaml-core.h']
    input_hashes = {path: sha256(path) for path in inputs}

    compiler_env = dict(os.environ, XLANG_PACKAGE_PATH=str(package_root))
    artifact_env = os.environ.copy()
    artifact_env.pop('XLANG_PACKAGE_PATH', None)
    results = []
    with tempfile.TemporaryDirectory(prefix='xlang-yaml-test-') as directory:
        work = Path(directory)
        deployed = work / 'standalone'
        deployed.mkdir()
        shutil.copy2(binary, deployed)
        if not windows:
            artifact_env['LD_LIBRARY_PATH'] = str(deployed)
        for relative, output in cases:
            source = package / relative
            executable = deployed / (source.stem + executable_suffix)
            run([cli, 'check', source], cli.parent, compiler_env)
            run([cli, 'run', source], cli.parent, compiler_env, output)
            run([cli, 'build', source, '-o', executable], cli.parent, compiler_env)
            run([executable], deployed, artifact_env, output)
            results.append({'case': relative, 'check': True, 'jit': True, 'aot': True})

        native = deployed / ('native-test' + executable_suffix)
        link = [binary] if windows else [f'-L{binary.parent}', f'-l:{binary.name}']
        run(['gcc', '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror',
             source_root / 'test/native.c', *link, '-o', native], work, compiler_env)
        run([native], deployed, artifact_env, 'YAML C boundaries ok')
        results.append({'case': 'test/native.c', 'dynamic_c_consumer': True})
        if args.native_work:
            faults = work / ('allocation-failures' + executable_suffix)
            options = [] if windows else ['-D_POSIX_C_SOURCE=200809L', '-pthread']
            common = ['gcc', '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', *options,
                      '-isystem', cli.parent / 'include']
            constants = check_stream_constants(package, headers, work, common, compiler_env)
            results.append({'case': 'stream_constants.c', 'verified_constants': constants})
            objects = []
            for unit in ('yaml_binding', 'yaml_stream'):
                bridge = work / f'{unit}-alloc.o'
                run([*common, '-isystem', headers, '-Dmalloc=xl_yaml_test_malloc',
                     '-Dcalloc=xl_yaml_test_calloc', '-c', source_root / 'native' / f'{unit}.c',
                     '-o', bridge], work, compiler_env)
                objects.append(bridge)
            run([*common, source_root / 'test/allocation_failures.c', *objects, archive, '-lm',
                 '-o', faults], work, compiler_env)
            run([faults], work, artifact_env, 'YAML binding allocation failures ok')
            results.append({'case': 'test/allocation_failures.c', 'bridge_allocation_faults': True})
        version = run([cli, '--version'], cli.parent, compiler_env)

    for path, before in input_hashes.items():
        if sha256(path) != before:
            raise RuntimeError(f'Input changed during validation: {path}')
    report = {'platform': manifest['native']['platform'], 'version': version,
              'package': manifest['name'], 'packageVersion': manifest['version'],
              'runtime_sha256': {path.name: input_hashes[path] for path in inputs[:3]},
              'manifest_sha256': input_hashes[manifest_path], 'backend_sha256': digest,
              'source_sha256': {path.relative_to(package).as_posix(): input_hashes[path] for path in inputs
                                if path.is_relative_to(package) and path not in (manifest_path, binary)},
              'native_test_sha256': {path.relative_to(source_root).as_posix(): input_hashes[path] for path in inputs
                                     if path.is_relative_to(source_root)},
              'results': results}
    if args.native_work:
        report['native_build_sha256'] = {path.name: input_hashes[path] for path in inputs
                                         if path.is_relative_to(upstream) or path.name == 'xrt_decl.h'}
    if args.receipt:
        args.receipt.write_text(json.dumps(report, indent=2) + '\n', encoding='utf-8')
    print(json.dumps(report, indent=2))


if __name__ == '__main__':
    main()
