"""Check MongoDB socket timeout overrides and pool reuse on an isolated local mongod.

Requires PyMongo and a test mongod executable. The fixture only enables server
test commands for its own short-lived loopback process and accepts no server URL.
"""

import argparse
from contextlib import contextmanager
import hashlib
import json
import os
from pathlib import Path
import shutil
import socket
import subprocess
import tempfile


# The two ping operations are delayed by the same amount. Only the first
# checkout should fail. The second uses the original URI timeout.
PROGRAM = r'''import mongodb

func main(...)
    string address = env.get("XLANG_TEST_CLIENT") ?? ""
    if address == "" then throw ValueError "Missing private test fixture" end
    auto pool = mongodb.Pool(address)
    pool.maxSize(1)
    auto first = pool.tryAcquire()
    if first == null then throw RuntimeError "Missing first checkout" end
    assert first.command("admin", "{\"hello\":1}").ok()
    first.setSocketTimeoutMs(150)
    auto failed = first.command("admin", "{\"ping\":1}")
    // MONGOC_ERROR_STREAM and MONGOC_ERROR_STREAM_SOCKET in 2.5.10.
    assert failed.errorDomain == 2 and failed.errorCode == 4
    first.close()

    auto second = pool.tryAcquire()
    if second == null then throw RuntimeError "Missing second checkout" end
    assert second.command("admin", "{\"ping\":1}").ok()
    second.close()
    pool.close()
    println("Client timeout and pool reset ok")
end
'''


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


@contextmanager
def isolated_server(binary, folder):
    from pymongo import MongoClient
    from pymongo.errors import AutoReconnect

    data = folder / 'data'
    data.mkdir()
    with socket.socket() as reserved:
        reserved.bind(('127.0.0.1', 0))
        port = reserved.getsockname()[1]
    cmd = [binary, '--dbpath', data, '--bind_ip', '127.0.0.1', '--port', str(port),
           '--wiredTigerCacheSizeGB', '0.25', '--setParameter', 'enableTestCommands=1']
    with (folder / 'server.log').open('xb') as log:
        proc = subprocess.Popen(cmd, stdin=subprocess.DEVNULL, stdout=log, stderr=subprocess.STDOUT)
        try:
            with MongoClient('127.0.0.1', port, directConnection=True, serverSelectionTimeoutMS=45000,
                             socketTimeoutMS=30000, retryReads=False) as client:
                info = client.admin.command('serverStatus')
                if proc.poll() is not None or info['pid'] != proc.pid:
                    raise RuntimeError('Server identity mismatch')
                try:
                    yield client.admin, port, info['version']
                finally:
                    if proc.poll() is None:
                        try:
                            client.admin.command('shutdown', force=True, timeoutSecs=1)
                        except AutoReconnect:
                            pass
        finally:
            try:
                proc.wait(timeout=20)
            except subprocess.TimeoutExpired:
                proc.terminate()
                proc.wait(timeout=20)


def invoke(command, cwd, env):
    proc = subprocess.run(command, cwd=cwd, env=env, capture_output=True, timeout=300)
    if proc.returncode:
        # Keep driver diagnostics and process configuration out of receipts.
        raise RuntimeError(f'{Path(command[0]).name} failed with exit code {proc.returncode}')
    return proc.stdout


def check(cli, root, binary):
    package = root / 'mongodb'
    manifest = package / 'xlang.package.json'
    native = package / 'native'
    files = [p for p in native.iterdir() if p.is_file()]
    inputs = [manifest, *files, *(package / 'src').glob('*.xl'), *(package / 'include').glob('*.h')]
    hashes = {p.relative_to(package).as_posix(): sha(p) for p in inputs}
    metadata = json.loads(manifest.read_bytes())
    if metadata['name'] != 'mongodb' or sha(native / metadata['native']['loadName']) != metadata['native']['sha256']:
        raise ValueError('Unexpected MongoDB package')
    report = dict(version=metadata['version'], platform=metadata['native']['platform'], inputs=hashes,
                  cliSha256=sha(cli), serverSha256=sha(binary), toolSha256=sha(Path(__file__)),
                  sourceSha256=hashlib.sha256(PROGRAM.encode()).hexdigest(), overrideMs=150,
                  originalMs=15000, delayMs=1200, results={})
    with tempfile.TemporaryDirectory(prefix='xlang-mongo-delay-') as tmp:
        folder = Path(tmp)
        source = folder / 'timeout.xl'
        source.write_text(PROGRAM, encoding='utf-8', newline='\n')
        exe = folder / ('timeout.exe' if os.name == 'nt' else 'timeout')
        clean = {k: v for k, v in os.environ.items() if not k.upper().startswith('XLANG_')}
        jit = dict(clean, XLANG_PACKAGE_PATH=str(root))
        invoke([cli, 'check', source], cli.parent, jit)
        invoke([cli, 'build', source, '-o', exe], cli.parent, jit)
        standalone = clean.copy()
        standalone['PATH' if os.name == 'nt' else 'LD_LIBRARY_PATH'] = str(folder)
        for lib in files:
            target = folder / lib.name
            if not target.exists():
                shutil.copy2(lib, target)
            if sha(target) != hashes['native/' + lib.name]:
                raise ValueError(f'Unexpected deployed dependency {lib.name}')

        with isolated_server(binary, folder) as (admin, port, version):
            report['serverVersion'] = version
            for mode, command, cwd, env in [('jit', [cli, 'run', source], cli.parent, jit),
                                            ('aot', [exe], folder, standalone)]:
                address = (f'mongodb://127.0.0.1:{port}/?directConnection=true&retryReads=false'
                           f'&socketTimeoutMS={report["originalMs"]}&appName=xlang-delay')
                delay = {'failCommands': ['ping'], 'appName': 'xlang-delay',
                         'blockConnection': True, 'blockTimeMS': report['delayMs']}
                before = admin.command('configureFailPoint', 'failCommand', mode={'times': 2}, data=delay)
                try:
                    output = invoke(command, cwd, dict(env, XLANG_TEST_CLIENT=address))
                finally:
                    after = admin.command('configureFailPoint', 'failCommand', mode='off')
                hits = after['count'] - before['count']
                if hits != 2 or b'Client timeout and pool reset ok' not in output:
                    raise ValueError(f'Incomplete {mode} timeout probe')
                report['results'][mode] = dict(delayedCommands=hits, socketError=True, nextCheckoutSucceeded=True)
    if any(sha(package / name) != digest for name, digest in hashes.items()):
        raise RuntimeError('Package changed during the probe')
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for option in ('cli', 'package-root', 'mongod', 'receipt'):
        parser.add_argument('--' + option, type=Path, required=True)
    args = parser.parse_args()
    if args.receipt.exists():
        parser.error('Choose a new receipt file')
    record = check(args.cli.resolve(), args.package_root.resolve(), args.mongod.resolve())
    with args.receipt.open('x', encoding='utf-8', newline='\n') as stream:
        json.dump(record, stream, indent=2, sort_keys=True)
        stream.write('\n')
    print('MongoDB delayed ping and pooled timeout restoration passed in JIT and standalone AOT')


if __name__ == '__main__':
    main()
