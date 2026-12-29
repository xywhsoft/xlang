from http.client import HTTPConnection
import json
import os
from pathlib import Path
import socket
import struct
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from service_check import invoke, running, run_test


def test(exe, work):
    path = work / "赛道 1.json"

    def times():
        conn = HTTPConnection("127.0.0.1",port,timeout=15)
        try:
            conn.request("GET","/standings")
            res = conn.getresponse()
            assert res.status == 200
            return json.loads(res.read())
        finally:
            conn.close()

    with running(exe,"http",path) as port, socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as a, \
            socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as b:
        for device in (a,b):
            device.settimeout(10)
            device.connect(("127.0.0.1",port))
        assert times()==dict(count=0,results=[])
        packet = struct.Struct("!2sBBHI")
        stamp = packet.pack(b"FL",1,1,301,13000)
        a.send(stamp)
        b.send(packet.pack(b"FL",1,2,302,10200))
        assert json.loads(b.recv(1000))["bib"]==302
        assert json.loads(a.recv(1000))==dict(bib=301,round=1,ms=13000,status="stored")
        b.send(stamp)
        assert json.loads(b.recv(1000))["status"]=="duplicate"
        b.send(packet.pack(b"FL",1,1,301,12999))
        assert json.loads(b.recv(1000))["status"]=="conflict"
        a.send(packet.pack(b"FL",1,1,303,10200))
        assert json.loads(a.recv(1000))["status"]=="stored"
        before = path.read_bytes()
        for bad in (stamp[:-1], stamp+b"x", b"XX"+stamp[2:],packet.pack(b"FL",1,4,4,1),packet.pack(b"FL",1,1,5,0)):
            a.send(bad)
            assert "error" in json.loads(a.recv(1000))
        assert path.read_bytes()==before
        saved = times()
        assert [row["gapMs"] for row in saved["results"]]==[0,0,2800]
        assert saved["results"][0]["rounds"]==[0,10200,0]
        assert [(row["bib"],row["rank"]) for row in saved["results"]]==[(302,1),(303,1),(301,3)]
        print("finishline network OK")
    with running(exe,"http",path) as port:
        assert times()==saved
        assert json.loads(invoke(exe,"finish",port,301,1,13000,cwd=work))["status"]=="duplicate"
        if os.getenv("SHOWCASE_PLAYWRIGHT"):
            print(invoke("node",Path(__file__).with_name("check_browser.cjs"),port,exe,cwd=work))
            assert times()["count"]==4
        print("finishline restart OK")


if __name__=="__main__":
    run_test("finishline",test)
