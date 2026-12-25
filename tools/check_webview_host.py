"""Exercise the standalone WebView with a caller-owned GUI loop and failed creation."""

import argparse
import json
import os
from pathlib import Path
import shlex
import shutil
import subprocess
import tempfile

if __package__:
    from .check_native_extlib import check_output, run, sha256
else:
    from check_native_extlib import check_output, run, sha256


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cli', type=Path, required=True)
    parser.add_argument('--package-root', type=Path, required=True)
    parser.add_argument('--headers', type=Path, required=True, help='include root containing webview/webview.h')
    parser.add_argument('--receipt', type=Path)
    parser.add_argument('--timeout', type=int, default=60, help='maximum seconds per build or runtime step')
    args = parser.parse_args()
    cli = args.cli.resolve(strict=True)
    source = args.package_root.resolve(strict=True) / 'webview'
    headers = args.headers.resolve(strict=True)
    header = headers / 'webview/webview.h'
    binding = Path(__file__).resolve().parents[1] / 'lib/bindings/webview/native/webview_binding.c'
    manifest = source / 'xlang.package.json'
    package = json.loads(manifest.read_text(encoding='utf-8'))
    if args.timeout <= 0:
        parser.error('--timeout must be positive')

    def execute(command, environment, cwd):
        return run(command, environment, cwd, timeout=args.timeout)

    windows = os.name == 'nt'
    bridge = package['native']['loadName']
    if (package['dependencies'] or sha256(source / 'native' / bridge) != package['native']['sha256']):
        parser.error('Expected an independent WebView package and its matching native bridge')
    libraries = ['-lole32'] if windows else shlex.split(subprocess.check_output(
        ['pkg-config', '--cflags', '--libs', 'gtk+-3.0'], text=True))
    flags = ['gcc', '-std=c11', '-Wall', '-Wextra', '-Werror', '-O2']
    flags += ['-static-libgcc'] if windows else ['-fPIC']
    env = os.environ.copy()
    env.pop('XLANG_PACKAGE_PATH', None)
    if 'creationDiagnostics' in package['native']:
        env['XLANG_WEBVIEW_DIAGNOSTICS'] = '1' if package['native']['creationDiagnostics'] else '0'
    search = 'PATH' if windows else 'LD_LIBRARY_PATH'
    cases = {'test/hosted.xl': 'WebView external host ok',
             'test/unavailable.xl': 'WebView unavailable backend ok'}
    if (source / 'test/native_close.xl').is_file():
        cases['test/native_close.xl'] = 'WebView native close ok'
    if (source / 'test/window_layout.xl').is_file():
        cases['test/window_layout.xl'] = 'WebView native layout ok'
    engine = [cli.with_name(name) for name in (('xl.dll', 'xlc.dll') if windows else ('libxl.so', 'libxlc.so'))]
    inputs = [cli, *engine, header, binding, manifest, *source.glob('native/*'), *source.glob('include/*.h'),
              *source.glob('src/*.xl'), *(source / name for name in cases),
              *(source / 'test' / name for name in ('host_fixture.c', 'host_fixture.xl', 'embedding.c',
                                                    'slot_lifetime.c'))]
    if 'creationDiagnostics' in package['native']:
        inputs.append(binding.parent / 'webview_diagnostics.h')
    threads = source / 'test/owner_threads.c'
    if threads.exists():
        inputs.append(threads)
    before = {path: sha256(path) for path in inputs}
    results = []
    with tempfile.TemporaryDirectory(prefix='webview-host-') as tmp:
        root = Path(tmp)
        view = root / 'webview'
        shutil.copytree(source, view)
        host = root / 'webviewfixture'
        (host / 'native').mkdir(parents=True)
        (host / 'src').mkdir()
        dll = host / 'native' / ('host_fixture.dll' if windows else 'libhost_fixture.so')
        execute([*flags, '-shared', view / 'test/host_fixture.c', *libraries, '-o', dll], env, root)
        shutil.copy2(view / 'test/host_fixture.xl', host / 'src/webviewfixture.xl')
        link = 'native/' + dll.name
        spec = {'format': 'xlang-package-1', 'name': host.name, 'version': '1.0.0',
                'abiVersion': '1', 'kind': 'demo6-extlib', 'dependencies': [],
                'artifact': {'kind': 'source', 'xlSources': ['src/webviewfixture.xl'], 'xrtModules': []},
                'links': [link], 'loadlibs': [link],
                'native': {'singleton': True, 'loadName': dll.name, 'version': '1.0.0',
                           'linkage': 'dynamic', 'platform': package['native']['platform'], 'sha256': sha256(dll)}}
        (host / 'xlang.package.json').write_text(json.dumps(spec), encoding='utf-8')
        work = root / 'standalone'
        shutil.copytree(view / 'native', work)
        shutil.copy2(dll, work)
        embedding = work / ('native_host.exe' if windows else 'native_host')
        execute([*flags, '-isystem', cli.parent / 'include', '-I', view / 'include', view / 'test/embedding.c',
             work / bridge, *libraries, '-o', embedding], env, work)
        embedding_output = execute([embedding], {**env, search: str(work)}, work)
        retry = 'test/close_retry.xl' in package.get('coverage', {}).get('tests', [])
        if retry and 'WebView 6 reply pairs and balanced owners ok' not in embedding_output.splitlines():
            raise RuntimeError('Missing WebView SDK and managed reply comparison')
        slots = work / ('slots.exe' if windows else 'slots')
        vendor = work / ('libwebview-0.12.dll' if windows else 'libwebview.so')
        slot_flags = ['-DXL_SERVICE_BUILD_DLL'] if windows else ['-pthread']
        execute([*flags, *slot_flags, '-isystem', cli.parent / 'include', '-isystem', headers,
             '-I', binding.parent, view / 'test/slot_lifetime.c', vendor, '-o', slots], env, work)
        slot_output = execute([slots], {**env, search: str(work)}, work)
        reentry = 'test_script_reentry(' in (view / 'test/slot_lifetime.c').read_text(encoding='utf8')
        if reentry and 'WebView nested script installation guards ok' not in slot_output.splitlines():
            raise RuntimeError('Missing WebView nested script installation coverage')
        if retry and 'WebView failed close, dispatch drain and retry ok' not in slot_output.splitlines():
            raise RuntimeError('Missing WebView failed close and retry coverage')
        if threads in before:
            owners = work / ('owners.exe' if windows else 'owners')
            execute([*flags, *slot_flags, '-isystem', cli.parent / 'include', '-isystem', headers,
                     '-I', binding.parent, view / 'test/owner_threads.c', vendor, '-o', owners], env, work)
            text = execute([owners], {**env, search: str(work)}, work)
            if 'WebView cross-thread stop and collection ok' not in text.splitlines():
                raise RuntimeError('Missing WebView cross-thread stop and cleanup coverage')
        for case, expected in cases.items():
            launch = env.copy()
            if case == 'test/unavailable.xl':
                for key in ('DISPLAY', 'WAYLAND_DISPLAY'):
                    launch.pop(key, None)
            dev = {**launch, 'XLANG_PACKAGE_PATH': str(root)}
            test = view / case
            exe = work / (test.stem + ('.exe' if windows else ''))
            execute([cli, 'check', test], dev, cli.parent)
            check_output([cli, 'run', test], dev, cli.parent, expected, args.timeout)
            execute([cli, 'build', test, '-o', exe], dev, cli.parent)
            check_output([exe], {**launch, search: str(work)}, work, expected, args.timeout)
            results.append({'case': case, 'check': True, 'jit': True, 'aot': True})
    if any(sha256(item) != digest for item, digest in before.items()):
        raise RuntimeError('WebView host test inputs changed')
    report = {'platform': package['native']['platform'], 'manifest_sha256': before[manifest],
              'cli_sha256': before[cli], 'runtime_sha256': {p.name: before[p] for p in [cli, *engine]},
              'binding_sha256': before[binding], 'sdk_header_sha256': before[header],
              'nativeEmbedding': True, 'slotLifetime': True, 'results': results,
              'failureCondition': 'COM MTA instead of STA' if windows else 'no GTK display',
              'inputs': {p.relative_to(source).as_posix(): digest for p, digest in before.items()
                         if p.is_relative_to(source)}}
    if threads in before:
        report['simulatedOwnerThreads'] = 2
    if reentry:
        report['simulatedScriptReentry'] = True
    if retry:
        report['replyPairs'] = 6
        report['balancedReplyOwners'] = True
        report['closeRetryAfterDrain'] = True
    if 'creationDiagnostics' in package['native']:
        report['creationDiagnostics'] = package['native']['creationDiagnostics']
        report['diagnosticsHeaderSha256'] = before[binding.parent / 'webview_diagnostics.h']
    data = json.dumps(report, indent=2) + '\n'
    if args.receipt:
        args.receipt.write_text(data, encoding='utf-8')
    print(data, end='')


if __name__ == '__main__':
    main()
