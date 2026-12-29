"""Exercise the managed OIDC callback against the pinned SDK without a server."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

TOOLS = Path(__file__).resolve().parent
BINDING = TOOLS.parent / 'lib/bindings/mongodb'
SOURCE = TOOLS / 'fixtures/mongodb_oidc_probe.c'
SCENARIO = TOOLS / 'fixtures/mongodb_oidc.xl'
EXPECTED = b'MongoDB managed OIDC request snapshots and callback recovery ok'


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def check(package, sdk, cli, work):
    windows = os.name == 'nt'
    output = work / 'packages/mongodb'
    shutil.copytree(package, output)
    native = output / 'native'
    manifest = output / 'xlang.package.json'
    info = json.loads(manifest.read_bytes())
    bridge = native / info['native']['loadName']
    original = package / bridge.relative_to(output)
    if bridge.resolve().parent != native.resolve() or sha(bridge) != info['native']['sha256']:
        raise ValueError('Unexpected MongoDB candidate')
    if b'xl_test_oidc_request' in original.read_bytes():
        raise ValueError('Fixture is present in the normal package')
    inputs = [SOURCE, SCENARIO, original, package / 'xlang.package.json', Path(__file__)]
    libs = [native / (name + ('.dll' if windows else '.so.2')) for name in ('libmongoc2', 'libbson2')]
    inputs.extend(package / 'native' / lib.name for lib in libs)
    before = {p.name: sha(p) for p in inputs}
    env = dict(os.environ, TEMP=str(work), TMP=str(work), TMPDIR=str(work), XLANG_PACKAGE_PATH=str(output.parent))
    flags = (['-DXL_SERVICE_BUILD_DLL', '-static-libgcc'] if windows else
             ['-fPIC', '-pthread', '-Wl,-z,defs', '-Wl,--disable-new-dtags,-rpath,$ORIGIN'])
    includes = [arg for folder in (sdk / 'bson-2.5.10', sdk / 'mongoc-2.5.10', cli.parent / 'include')
                for arg in ('-isystem', folder)]
    tests = {}

    def run(step, args, check_text=False, cwd=work):
        result = subprocess.run(list(map(str, args)), cwd=cwd, env=env, capture_output=True, timeout=1800)
        if result.returncode or (check_text and result.stdout.strip() != EXPECTED):
            # Only test constants are used. Keep application outputs out of the receipt.
            raise RuntimeError(f'OIDC fixture {step} failed ({result.returncode})')
        tests[step] = hashlib.sha256(result.stdout).hexdigest()

    run('native', ['gcc', '-std=c11', '-O1', '-shared', *flags, '-I', BINDING / 'native', *includes,
                   SOURCE, *libs, '-lws2_32' if windows else '-ldl', '-o', bridge])
    with (output / 'src/oidc.xl').open('a', encoding='utf8') as stream:
        stream.write('\nextern "xl_test_oidc_request" @no_raise func _testOidcRequest(c_int kind) as c_int\n'
                     'export func testOidcRequest(int kind) as int\n'
                     '    return int(_testOidcRequest(c_int(kind)))\nend\n')
    info['native']['sha256'] = sha(bridge)
    manifest.write_text(json.dumps(info, ensure_ascii=False), encoding='utf8')
    stage = work / 'standalone'
    stage.mkdir()
    app = stage / ('oidc.exe' if windows else 'oidc')
    for library in (bridge, *libs):
        shutil.copyfile(library, stage / library.name)
    run('check', [cli, 'check', SCENARIO])
    run('jit', [cli, 'run', SCENARIO], True)
    run('build', [cli, 'build', SCENARIO, '-o', app])
    env.pop('XLANG_PACKAGE_PATH')
    if not windows:
        env['LD_LIBRARY_PATH'] = str(stage)
    run('aot', [app], True, stage)
    if tests['jit'] != tests['aot'] or before != {p.name: sha(p) for p in inputs}:
        raise ValueError('OIDC fixture output or original package changed')
    return dict(inputs=before, steps=tests, executable=sha(app), testBridge=sha(bridge), externalService=False)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('package-root', 'sdk-root', 'cli', 'receipt'):
        parser.add_argument('--' + name, type=Path, required=True)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix='xlang-mongodb-oidc-') as folder:
        work = Path(folder).resolve()
        if work.parent != Path(tempfile.gettempdir()).resolve():
            raise ValueError('Unexpected OIDC scratch directory')
        proof = check(args.package_root.resolve() / 'mongodb', args.sdk_root.resolve(), args.cli.resolve(), work)
    args.receipt.write_text(json.dumps(proof, indent=2) + '\n', encoding='utf8')
    print(EXPECTED.decode('ascii'))


if __name__ == '__main__':
    main()
