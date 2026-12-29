"""Independent RESP2 producer and two competing inventory terminals."""
from pathlib import Path
import socket
import sys
from concurrent.futures import ThreadPoolExecutor

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from service_check import invoke, running, run_test


def frame(*parts):
    result = b"*%d\r\n" % len(parts)
    for part in parts:
        raw = str(part).encode()
        result += b"$%d\r\n" % len(raw) + raw + b"\r\n"
    return result


def read(sock, until):
    data = b""
    while len(data) < len(until):
        block = sock.recv(len(until) - len(data))
        assert block
        data += block
    assert data == until, data


def test(exe, work):
    path = work / "仓位.json"
    with running(exe, "tcp", path) as port:
        def connect():
            return socket.create_connection(("127.0.0.1", port), timeout=15)

        with connect() as a, connect() as b:
            first = frame("SET", "东", 10, "NX")
            cut = first.index("东".encode()) + 1
            a.sendall(first[:cut])
            b.sendall(frame("GET", "东"))
            read(b, b"$-1\r\n")
            a.sendall(first[cut:] + first + frame("GET", "东"))
            read(a, b"+OK\r\n$-1\r\n$2\r\n10\r\n")

            def take(s):
                s.sendall(frame("INCRBY", "东", -7))
                with s.makefile("rb") as stream:
                    return stream.readline()
            with ThreadPoolExecutor(2) as pool:
                assert sorted(pool.map(take, (a, b))) == [b"-ERR stock out of range\r\n", b":3\r\n"]
            a.sendall(frame("TRANSFER", "东", "西", 2) + frame("MGET", "西", "南", "东"))
            read(a, b"+OK\r\n*3\r\n$1\r\n2\r\n$-1\r\n$1\r\n1\r\n")
            with connect() as bad:
                bad.sendall(b"*1\r\n$300\r\n")
                try:
                    assert bad.recv(1) == b""
                except ConnectionResetError:
                    pass
            b.sendall(frame("ping"))
            read(b, b"+PONG\r\n")
            a.sendall(frame("MSETNX","北",7,"东",0)+frame("GET","北")+frame("MSETNX","北",8,"中",9))
            read(a,b":0\r\n$-1\r\n:1\r\n")
        with connect() as cut:
            cut.sendall(frame("SET", "东", 8)[:-1])
        print("stockroom network OK")
    with running(exe, "tcp", path) as port:
        assert invoke(exe, "send", port, "MGET", "东", "西", "南", cwd=work).splitlines() == ["1", "2", "(未建仓)"]
        assert invoke(exe, "send", port, "INCRBY", "西", 1, cwd=work).strip() == ":3"
        assert invoke(exe,"send",port,"MGET","北","中",cwd=work).splitlines()==["8","9"]
        print("stockroom restart OK")


if __name__ == "__main__":
    run_test("stockroom", test)
