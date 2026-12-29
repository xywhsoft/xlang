from pathlib import Path
import json
import socket
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from service_check import encode, invoke, running, run_test


def test(exe, work):
    filename = work / "雨量记录.json"
    first = {"op":"sample","station":"north","seq":1,"mm10":45}
    with running(exe, "udp", filename) as port, socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as north, \
            socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as south:
        address = ("127.0.0.1", port)
        for node in (north,south):
            node.bind(("127.0.0.1",0))
            node.settimeout(8)

        def read(node):
            data, origin = node.recvfrom(4096)
            assert origin == address and len(data)<=1024
            return json.loads(data)

        def request(obj):
            north.sendto(obj if isinstance(obj, bytes) else encode(obj),address)
            return read(north)

        north.sendto(encode(first),address)
        south.sendto(encode(dict(first, station="south", mm10=0)),address)
        assert read(south)["station"]=="south"
        assert read(north)["station"]=="north"
        assert request(first)["status"]=="duplicate"
        assert request(dict(first,mm10=7))["error"]=="sequence conflict"
        newest = request(dict(first,seq=3,mm10=56))
        assert newest["gaps"]==1 and newest["alert"] and newest["total10"]==101
        assert request(dict(first,seq=2))["status"]=="late"
        window = request({"op":"history","station":"north","count":6})
        assert window["values10"] == [45,56] and window["gaps"] == 1
        assert "error" in request({"op":"history","station":"north","count":7})
        before=filename.read_bytes()
        assert request(dict(op="alerts",threshold10=101))==dict(threshold10=101,wet=["north"],gaps=["north"])
        assert "error" in request(dict(op="alerts",threshold10=-1))
        for invalid in (b"{",b"\xff",b"x"*1025,dict(first,mm10=-1),dict(first,seq=0),dict(first,station="")):
            assert "error" in request(invalid)
        assert filename.read_bytes()==before
        assert sorted(request({"op":"list"})["stations"])==["north","south"]
        print("weather UDP OK", flush=True)
    with running(exe, "udp", filename) as port:
        def client(*args):
            return json.loads(invoke(exe,args[0],port,*args[1:],cwd=work))

        assert client("sample","north",3,56)["status"]=="duplicate"
        assert client("sample","north",4,10)["total10"]==111
        history = client("history","north",2)
        assert history["values10"] == [56,10] and history["peak10"] == 56 and history["sum10"] == 66
        assert client("alerts",112)==dict(threshold10=112,wet=[],gaps=["north"])
        assert client("read","south")["total10"]==0
        assert sorted(client("list")["stations"])==["north","south"]
        assert client("trend","north")["need"] == 3
        for seq, rain in enumerate([0,1,2,3,4,5],1):
            client("sample","delta",seq,rain)
        assert client("trend","delta")==dict(station="delta",gaps=0,status="up",first10=3,last10=12,delta10=9)
        print("weather restart OK", flush=True)


if __name__ == "__main__":
    run_test("weatherhub", test)
