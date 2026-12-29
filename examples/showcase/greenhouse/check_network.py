"""Exercise a small MQTT 3.1.1 subset with an independent wire client and xlang CLI."""
from pathlib import Path
import json
import socket
import struct
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from service_check import invoke, running, run_test


def word(n):
    return struct.pack(">H",n)


def field(value):
    return word(len(value)) + value


def packet(first, body=b""):
    assert len(body) < 128
    return bytes((first, len(body))) + body


def read_exact(peer, size):
    data = bytearray()
    while len(data) < size:
        more = peer.recv(size - len(data))
        if not more:
            raise AssertionError(f"unexpected EOF after {len(data)} of {size}")
        data.extend(more)
    return bytes(data)


def frame(peer):
    header = read_exact(peer,2)
    assert header[1]<128
    return header + read_exact(peer,header[1])


def connect(port, name):
    peer = socket.create_connection(("127.0.0.1",port),timeout=12)
    hello = packet(0x10,field(b"MQTT")+b"\x04\x02\x00\x3c"+field(name))
    peer.sendall(hello[:1])
    peer.sendall(hello[1:])
    assert frame(peer)==packet(0x20,b"\0\0")
    return peer


def subscribe(peer, *filters):
    peer.sendall(packet(0x82,word(301)+b"".join(field(f)+b"\0" for f in filters)))
    return frame(peer)


def test(exe,work):
    saved=work / "温棚.json"
    topic=b"house/north/temp"
    other=b"house/east/humidity"
    with running(exe,"mqtt",saved) as port:
        with connect(port,b"screen") as screen,connect(port,b"sensor") as sensor:
            assert subscribe(screen,b"house/+/temp",b"house/north/#")==packet(0x90,word(301)+b"\0\0")
            sensor.sendall(packet(0x30,field(other)+b"700"))
            publish=packet(0x33,field(topic)+word(42)+b"215")
            sensor.sendall(publish[:7])
            screen.sendall(packet(0xc0))
            assert frame(screen)==packet(0xd0)
            sensor.sendall(publish[7:]+packet(0xc0))
            assert frame(sensor)==packet(0x40,word(42))
            assert frame(sensor)==packet(0xd0)
            assert frame(screen)==packet(0x30,field(topic)+b"215")
            screen.sendall(packet(0xc0))
            assert frame(screen)==packet(0xd0)  # two matching filters, one publication
            cancel = packet(0xa2,word(305)+field(b"house/+/temp"))
            screen.sendall(cancel[:3])
            screen.sendall(cancel[3:])
            assert frame(screen)==packet(0xb0,word(305))
            sensor.sendall(packet(0x30,field(topic)+b"216"))
            assert frame(screen)==packet(0x30,field(topic)+b"216")  # still matches north/#
            screen.sendall(packet(0xa2,word(306)+field(b"house/north/#")+field(topic)))
            assert frame(screen)==packet(0xb0,word(306))
            sensor.sendall(packet(0x32,field(topic)+word(44)+b"217"))
            assert frame(sensor)==packet(0x40,word(44))
            screen.sendall(packet(0xc0))
            assert frame(screen)==packet(0xd0)
            assert subscribe(screen,topic)==packet(0x90,word(301)+bytes(1))
            assert frame(screen)==packet(0x31,field(topic)+b"215")
            with connect(port,b"invalid") as invalid:
                invalid.sendall(packet(0xa2,word(0)+field(topic)))
                assert invalid.recv(1)==b""
            print("unsubscribe OK",flush=True)
            with connect(port,b"late") as late:
                assert subscribe(late,b"outside/#")==packet(0x90,word(301)+b"\x80")
                assert subscribe(late,b"house/#")==packet(0x90,word(301)+b"\0")
                assert frame(late)==packet(0x31,field(topic)+b"215")
            with connect(port,b"bad") as bad:
                bad.sendall(packet(0x33,field(topic)+word(6)+b"999"))
                assert bad.recv(1)==b""
            sensor.sendall(packet(0xe0))
            screen.sendall(packet(0xe0))
        print("greenhouse network OK",flush=True)
    with running(exe,"mqtt",saved) as port:
        def cli(op,*args):
            return invoke(exe,op,port,*args,cwd=work)
        assert "house/north/temp 215" in cli("read","house/+/temp")
        assert "PUBACK" in cli("send","house/north/temp","-28")
        assert "house/north/temp -28" in cli("read","house/#")
        with connect(port,b"active") as active:
            assert subscribe(active,topic)==packet(0x90,word(301)+b"\0")
            assert frame(active)==packet(0x31,field(topic)+b"-28")
            assert "PUBACK" in cli("clear","house/north/temp")
            assert frame(active)==packet(0x30,field(topic))
        with connect(port,b"empty") as empty:
            assert subscribe(empty,b"house/#")==packet(0x90,word(301)+b"\0")
            empty.sendall(packet(0xc0))
            assert frame(empty)==packet(0xd0)
        def report():
            return json.loads(invoke(exe,"report",saved,cwd=work))
        assert report()==[]
        assert "PUBACK" in cli("send","house/north/humidity","0")
        assert report()==[dict(zone="north",humidity10=0,complete=False)]
        assert "PUBACK" in cli("send","house/north/temp","-15")
        assert report()==[dict(zone="north",humidity10=0,temp10=-15,complete=True)]
        assert "PUBACK" in cli("clear","house/north/humidity")
        assert report()==[dict(zone="north",temp10=-15,complete=False)]
        print("greenhouse restart OK",flush=True)


if __name__ == "__main__":
    run_test("greenhouse",test)
