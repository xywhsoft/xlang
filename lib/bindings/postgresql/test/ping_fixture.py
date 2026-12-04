"""Run the PostgreSQL qualification with local rejecting and offline endpoints."""

import os
import socket
import struct
import subprocess
import sys
import threading


def receive(connection, length):
    data = bytearray()
    while len(data) < length:
        chunk = connection.recv(length - len(data))
        if not chunk:
            raise EOFError('The libpq client truncated the startup packet')
        data.extend(chunk)
    return data


def serve(listener, done, results):
    fields = b'SFATAL\0VFATAL\0C57P03\0MPostgreSQL test service is starting\0\0'
    rejection = b'E' + struct.pack('!I', len(fields) + 4) + fields
    while not done.is_set():
        try:
            connection, _ = listener.accept()
        except TimeoutError:
            continue
        try:
            with connection:
                connection.settimeout(3)
                length, = struct.unpack('!I', receive(connection, 4))
                if not 8 <= length <= 10000:
                    raise ValueError('Unexpected libpq startup packet length')
                packet = receive(connection, length - 4)
                if packet[:2] != b'\0\3':
                    raise ValueError('Expected a PostgreSQL protocol 3 startup packet')
                connection.sendall(rejection)
            results.append(None)
        except (OSError, ValueError, EOFError) as error:
            results.append(error)


def main(command):
    if not command:
        raise SystemExit(f'Usage: {sys.argv[0]} command [args]')
    with socket.socket() as listener, socket.socket() as offline:
        listener.bind(('127.0.0.1', 0))
        listener.listen()
        listener.settimeout(0.2)
        offline.bind(('127.0.0.1', 0))
        environment = {**os.environ,
                       'XLANG_PG_PING_REJECT_PORT': str(listener.getsockname()[1]),
                       'XLANG_PG_PING_OFFLINE_PORT': str(offline.getsockname()[1]),
                       'XLANG_PG_PING_EXPECTED_ENCODING': 'LATIN1',
                       'PGCLIENTENCODING': 'LATIN1'}
        done = threading.Event()
        results = []
        server = threading.Thread(target=serve, args=(listener, done, results))
        server.start()
        try:
            status = subprocess.run(command, env=environment, check=False).returncode
        finally:
            done.set()
            server.join()
    if status:
        return status
    if not results or any(error is not None for error in results):
        raise RuntimeError(f'Rejecting endpoint observations: {results}')
    print(f'PostgreSQL rejection fixture ok ({len(results)} startup replies)')
    return 0


if __name__ == '__main__':
    raise SystemExit(main(sys.argv[1:]))
