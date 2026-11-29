"""Exercise real process startup, framing errors and stdio shutdown."""
from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
import subprocess

from check_language_snapshots import Client


def initialization():
    value = {'jsonrpc': '2.0', 'id': 1, 'method': 'initialize', 'params': {'capabilities': {}}}
    body = json.dumps(value).encode('utf8')
    return f'Content-Length: {len(body)}\r\n\r\n'.encode('ascii') + body


def broken_output(command, directory):
    with subprocess.Popen(command, cwd=directory, stdin=subprocess.PIPE,
                          stdout=subprocess.PIPE, stderr=subprocess.PIPE) as process:
        process.stdout.close()
        try:
            process.stdin.write(initialization())
            process.stdin.flush()
            return process.wait(timeout=10)
        finally:
            if process.poll() is None:
                process.kill()
                process.wait(timeout=10)


def verify_live_input_shutdown(server, compiler, directory):
    client = Client(server, compiler, directory)
    try:
        client.send('initialize', {'capabilities': {}}, 1)
        reply, _ = client.reply(1)
        version = reply['result']['serverInfo']['version']
        assert reply['result']['capabilities']['positionEncoding'] == 'utf-16', reply
        client.send('shutdown', {}, 2)
        assert client.reply(2)[0]['result'] is None
        client.send('exit')
        assert client.process.wait(timeout=10) == 0
        assert not client.process.stdin.closed
        return version
    finally:
        client.stop()
        for stream in (client.process.stdin, client.process.stdout, client.process.stderr):
            stream.close()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--server', type=Path, required=True)
    parser.add_argument('--compiler', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    server = args.server.resolve(strict=True)
    compiler = args.compiler.resolve(strict=True)
    output = args.output.resolve()
    output.mkdir(parents=True)
    directory = output / '启动测试 😀'
    directory.mkdir()
    command = [str(server), '--compiler', str(compiler)]

    usage = subprocess.run([str(server), '--invalid-argument'], cwd=directory,
                           capture_output=True, timeout=10)
    assert usage.returncode == 2 and b'Usage:' in usage.stderr and not usage.stdout, usage
    for source, expected in ((b'', 1), (b'Content-Length: 64\r\n\r\n{', 2)):
        result = subprocess.run(command, input=source, cwd=directory,
                                capture_output=True, timeout=10)
        assert result.returncode == expected and not result.stdout, result
    assert broken_output(command, directory) == 2
    version = verify_live_input_shutdown(server, compiler, directory)
    evidence = dict(status='passed', checks=5, version=version,
                    serverSha256=hashlib.sha256(server.read_bytes()).hexdigest(),
                    cases=['invalid argv', 'EOF', 'truncated frame', 'closed stdout', 'shutdown with stdin open'])
    (output / 'result.json').write_text(json.dumps(evidence, indent=2) + '\n', encoding='utf8')
    print(json.dumps(evidence), flush=True)


if __name__ == '__main__':
    main()
