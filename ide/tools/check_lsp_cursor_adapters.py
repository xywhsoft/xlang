"""Exercise concurrent cursor guards through repeated analysis leases over stdio."""
import argparse
import json
from pathlib import Path

from check_language_definitions import position
from check_language_snapshots import digest
from check_lsp_automatic_diagnostics import AutomaticClient


def body(version):
    return ('\ufeff// 中文😀\r\nfunc choose(int left,string right) as int\r\n return left\r\nend\r\n'
            f'func main(...) as int\r\n int doneLocal{version}=choose(7,"hello")\r\n'
            f' return doneLocal{version}\r\nend\r\n')


def run(server, root):
    root.mkdir(parents=True)
    path = root / 'cursor😀.xl'
    path.write_bytes(b'// Only the open buffer is changed.\n')
    protected = {p: digest(p) for p in (path, server, Path(__file__))}
    rounds = []
    report = dict(status='failed', rounds=rounds, protected={str(k): v for k, v in protected.items()})
    client = AutomaticClient(server, root / 'absent/xl.exe', root)
    try:
        client.initialize('native')
        client.open(path, body(1))
        for version in range(1, 17):
            source = body(version)
            current = dict(textDocument=dict(uri=path.as_uri()), version=version)
            check, complete, signature = (version * 10 + i for i in (1000, 1001, 1002))
            methods = {check: ('xlang/check', current),
                       complete: ('textDocument/completion', dict(current, position=position(
                           source, source.index('return done') + len('return done')))),
                       signature: ('textDocument/signatureHelp', dict(current, position=position(
                           source, source.index('"hello"') + 2)))}
            order = list(methods) if version % 2 else list(reversed(methods))
            client.batch([dict(jsonrpc='2.0', id=i, method=methods[i][0], params=methods[i][1]) for i in order])
            replies = {}
            while len(replies) < 3:
                message = client.next()
                if 'id' not in message:
                    continue
                rid = message['id']
                assert rid in methods and rid not in replies and 'error' not in message, message
                replies[rid] = message['result']
                assert replies[rid]['version'] == version, message
            assert replies[check]['ok'] and not replies[check]['count'], replies[check]
            assert [i['label'] for i in replies[complete]['items']] == [f'doneLocal{version}'], replies[complete]
            assert replies[signature]['activeParameter'] == 1, replies[signature]
            assert replies[signature]['signatures'][0]['label'] == 'choose(int left, string right) as int'
            actors = [replies[r]['analysis'] for r in (check, complete, signature)]
            owner = {a['captureThreadId'] for a in actors}
            threads = [a[field] for a in actors for field in ('workerThreadId', 'adapterThreadId')]
            assert len(owner) == 1 and min(threads) > 0 and len(owner.union(threads)) == 7, actors
            cursor = [a['adapterThreadId'] for a in actors[1:]]
            assert not rounds or cursor == rounds[0]['adapters'], cursor
            rounds.append(dict(version=version, adapters=cursor))
            if version == 16:
                break  # Shut down with both published cursor guards still active.

            token = dict(token=version)
            client.send('xlang/suspendAnalysis', token, check + 3)
            ack, events = client.reply(check + 3)
            assert ack['result']['held'] and ack['result']['token'] == version, ack
            invalidated = [(e['method'], e['params']['queryId'], e['params']['version']) for e in events
                           if e.get('method') in ('xlang/completionInvalidated', 'xlang/signatureInvalidated')]
            assert sorted(invalidated) == [('xlang/completionInvalidated', complete, version),
                                            ('xlang/signatureInvalidated', signature, version)], invalidated
            client.change(path, body(version + 1), version + 1)
            state = client.call('xlang/analysisLeaseState')
            assert state['held'] and state['invalidated'] and state['deferred'] == 1, state
            assert client.call('xlang/resumeAnalysis', token) is None
        assert not client.stop() and client.process.returncode == 0
        assert all(digest(p) == h for p, h in protected.items())
        report['status'] = 'passed'
    finally:
        client.stop()
        (root / 'transcript.json').write_text(json.dumps(client.transcript, ensure_ascii=False), encoding='utf8')
        (root / 'result.json').write_text(json.dumps(report, indent=2) + '\n', encoding='utf8')
    print(json.dumps(dict(status=report['status'], rounds=len(rounds))))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--server', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    run(args.server.resolve(strict=True), args.output.resolve())
