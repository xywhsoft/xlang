"""Qualify a staged YAML package with C, xlang JIT and source-free AOT consumers."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import platform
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
    inputs = [cli, *(cli.with_name(name) for name in runtime_names), manifest_path, binary,
              package / 'src/yaml.xl', package / 'examples/document.xl', package / 'test/boundaries.xl',
              source_root / 'test/native.c']
    if args.native_work:
        upstream = args.native_work.resolve(strict=True)
        archive = upstream / f"libfyaml-{manifest['native']['platform']}/libfyaml_static.a"
        headers = upstream / f"libfyaml-{manifest['native']['version']}/include"
        inputs += [archive, source_root / 'native/yaml_binding.c', source_root / 'test/allocation_failures.c']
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
        for relative, expected in [('examples/document.xl', 'YAML document ok'),
                                   ('test/boundaries.xl', 'YAML boundaries ok')]:
            source = package / relative
            executable = deployed / (source.stem + executable_suffix)
            run([cli, 'check', source], cli.parent, compiler_env)
            run([cli, 'run', source], cli.parent, compiler_env, expected)
            run([cli, 'build', source, '-o', executable], cli.parent, compiler_env)
            run([executable], deployed, artifact_env, expected)
            results.append({'case': relative, 'check': True, 'jit': True, 'aot': True})

        native = deployed / ('native-test' + executable_suffix)
        link = [binary] if windows else [f'-L{binary.parent}', f'-l:{binary.name}']
        run(['gcc', '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror',
             source_root / 'test/native.c', *link, '-o', native], work, compiler_env)
        run([native], deployed, artifact_env, 'YAML C boundaries ok')
        results.append({'case': 'test/native.c', 'dynamic_c_consumer': True})
        if args.native_work:
            bridge = work / 'yaml-alloc.o'
            faults = work / ('allocation-failures' + executable_suffix)
            options = [] if windows else ['-D_POSIX_C_SOURCE=200809L', '-pthread']
            common = ['gcc', '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', *options]
            run([*common, '-isystem', headers, '-Dmalloc=xl_yaml_test_malloc',
                 '-Dcalloc=xl_yaml_test_calloc', '-c', source_root / 'native/yaml_binding.c',
                 '-o', bridge], work, compiler_env)
            run([*common, source_root / 'test/allocation_failures.c', bridge, archive, '-lm',
                 '-o', faults], work, compiler_env)
            run([faults], work, artifact_env, 'YAML binding allocation failures ok')
            results.append({'case': 'test/allocation_failures.c', 'bridge_allocation_faults': True})
        version = run([cli, '--version'], cli.parent, compiler_env)

    if any(sha256(path) != before for path, before in input_hashes.items()):
        raise RuntimeError('A compiler or package input changed during validation')
    report = {'platform': manifest['native']['platform'], 'version': version,
              'runtime_sha256': {path.name: input_hashes[path] for path in inputs[:3]},
              'manifest_sha256': input_hashes[manifest_path], 'backend_sha256': digest,
              'results': results}
    if args.receipt:
        args.receipt.write_text(json.dumps(report, indent=2) + '\n', encoding='utf-8')
    print(json.dumps(report, indent=2))


if __name__ == '__main__':
    main()
