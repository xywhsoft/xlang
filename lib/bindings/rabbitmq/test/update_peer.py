"""Run a command with a single-use loopback AMQP 0-9-1 fixture, using only dummy data."""

import os
import socket
from struct import pack, unpack
import subprocess
import sys
import threading


def read(stream, length):
    data = stream.read(length)
    if len(data) != length:
        raise EOFError('Short AMQP fixture input')
    return data


def expect(stream, channel, group, method, fields=None):
    kind, number, length = unpack('>BHI', read(stream, 7))
    if (kind, number) != (1, channel) or not 4 <= length <= 4088:
        raise ValueError(f'Invalid frame for {group}.{method} on channel {channel}')
    body = read(stream, length)
    if read(stream, 1) != b'\xce' or body[:4] != pack('>HH', group, method):
        raise ValueError(f'Expected {group}.{method} on channel {channel}')
    if fields is not None and body[4:] != fields:
        raise ValueError(f'Incorrect fields for {group}.{method}')


def send(conn, channel, group, method, fields=b''):
    conn.sendall(pack('>BHIHH', 1, channel, 4 + len(fields), group, method) + fields + b'\xce')


def short(text):
    return pack('>B', len(text)) + text


def long_string(text):
    return pack('>I', len(text)) + text


def open_channel(conn, stream, number):
    expect(stream, number, 20, 10)
    send(conn, number, 20, 11, long_string(b''))


def handshake(conn, stream):
    if read(stream, 8) != b'AMQP\0\0\x09\x01':
        raise ValueError('Expected AMQP 0-9-1')
    send(conn, 0, 10, 10, pack('>BBI', 0, 9, 0) + long_string(b'PLAIN') + long_string(b'en_US'))
    expect(stream, 0, 10, 11)
    send(conn, 0, 10, 30, pack('>HIH', 32, 4096, 0))
    expect(stream, 0, 10, 31)
    expect(stream, 0, 10, 40)
    send(conn, 0, 10, 41, short(b''))
    open_channel(conn, stream, 1)


def worker(conn, stream):
    expect(stream, 0, 10, 70, long_string(b'example') + short(b'scheduled renewal'))
    send(conn, 0, 10, 71)
    expect(stream, 1, 50, 10, b'\0\0' + short(b'jobs') + b'\x01' + pack('>I', 0))
    send(conn, 1, 50, 11, short(b'jobs') + pack('>II', 3, 0))
    expect(stream, 0, 10, 50)
    send(conn, 0, 10, 51)


def refusal(conn, stream):
    open_channel(conn, stream, 2)
    expect(stream, 0, 10, 70, long_string(b'x' * 3824) + short(('界' * 85).encode()))
    send(conn, 1, 20, 40, pack('>H', 404) + short(b'missing') + pack('>HH', 50, 10))
    send(conn, 0, 10, 71)
    expect(stream, 1, 20, 41, b'')
    for data in (b'v\0data', b''):
        expect(stream, 0, 10, 70, long_string(data) + short(b''))
        send(conn, 0, 10, 71)
    expect(stream, 0, 10, 70, long_string(b'unused') + short(b'test refusal'))
    send(conn, 0, 10, 50, pack('>H', 403) + short(b'refused') + pack('>HH', 10, 70))
    expect(stream, 0, 10, 51, b'')


def drop(conn, stream):
    expect(stream, 0, 10, 70, long_string(b'dropped') + short(b''))


def stall(conn, stream):
    expect(stream, 0, 10, 70, long_string(b'timeout') + short(b''))
    if stream.read(1):
        raise ValueError('Expected the client to disconnect on RPC timeout')


def pressure(conn, stream):
    """Interleave connection alarms with a channel RPC and a publish confirmation."""
    expect(stream, 1, 85, 10)
    send(conn, 0, 10, 60, short(b'disk\0limit'))
    send(conn, 1, 85, 11)
    send(conn, 0, 10, 61)
    expect(stream, 1, 60, 40)
    for expected in (2, 3):
        kind, channel, length = unpack('>BHI', read(stream, 7))
        if kind != expected or channel != 1 or length > 4096:
            raise ValueError('Expected a small content header and body')
        payload = read(stream, length)
        if read(stream, 1) != b'\xce' or (kind == 3 and payload != b'order-42'):
            raise ValueError('Unexpected order payload')
    send(conn, 0, 10, 60, short(b''))
    send(conn, 0, 10, 61)
    send(conn, 1, 60, 80, pack('>QB', 1, 0))
    # Keep the connection alive while the client verifies a zero-timeout poll.
    if stream.read(1):
        raise ValueError('Unexpected data after publish confirmation')


def serve(listener, handlers, errors):
    try:
        for handler in handlers:
            conn, _ = listener.accept()
            with conn, conn.makefile('rb') as stream:
                conn.settimeout(20)
                handshake(conn, stream)
                handler(conn, stream)
    except Exception as exc:
        errors.append(exc)


def main():
    scenarios = {'worker': (worker,), 'test': (refusal, drop, stall), 'pressure': (pressure,)}
    if len(sys.argv) < 3 or sys.argv[1] not in scenarios:
        raise SystemExit('Usage: python test/update_peer.py worker|test|pressure COMMAND ...')
    errors = []
    with socket.socket() as listener:
        listener.bind(('127.0.0.1', 0))
        listener.listen(2)
        listener.settimeout(600)
        peer = threading.Thread(target=serve, args=(listener, scenarios[sys.argv[1]], errors), daemon=True)
        peer.start()
        env = dict(os.environ, XLANG_RABBIT_UPDATE_PORT=str(listener.getsockname()[1]))
        result = subprocess.run(sys.argv[2:], env=env, timeout=720)
        peer.join(3)
        if errors:
            raise errors[0]
        if result.returncode:
            raise SystemExit(result.returncode)
        if peer.is_alive():
            raise TimeoutError('Incomplete loopback AMQP exchange')


if __name__ == '__main__':
    main()
