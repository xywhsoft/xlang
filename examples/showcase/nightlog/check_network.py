from http.client import HTTPConnection
import json
import os
from pathlib import Path
import socket
import sys
import time

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from service_check import invoke, running, run_test


def events(port):
    conn = HTTPConnection("127.0.0.1", port, timeout=8)
    try:
        conn.request("GET", "/events")
        res = conn.getresponse()
        assert res.status == 200
        return json.loads(res.read())
    finally:
        conn.close()


def wait_for(port, last, dropped):
    deadline = time.monotonic()+8
    while True:
        data = events(port)
        if (data["last"],data["dropped"]) == (last,dropped):
            return data["events"]
        assert time.monotonic()<deadline, data
        time.sleep(0.05)


def test(exe, work):
    path = work / "日志 快照.json"
    with running(exe,"http",path) as port, socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as a, \
            socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as b:
        target = ("127.0.0.1",port)
        a.sendto(b"<11>1 - server api - delay - <img src=x>  404",target)
        first = wait_for(port,1,0)[0]
        assert first == dict(id=1,level=3,facility=1,host="server",app="api",event="delay",text="<img src=x>  404")
        before = path.read_bytes()
        for packet in (b"invalid", b"<3>1 - a b - c - line\n2", b"x"*1025, b"<192>1 - a b - c - err", b"<1>1 - a b - c - \xff"):
            b.sendto(packet,target)
        assert wait_for(port,1,5)==[first] and path.read_bytes()==before
        b.sendto("<132>1 - lab dock - low - 电量不足".encode(),target)
        assert wait_for(port,2,5)[0]["level"]==4
        assert "submitted" in invoke(exe,"log",port,6,"store","boot","仓库上线",cwd=work)
        rows = wait_for(port,3,5)
        assert rows[0]["text"]=="仓库上线"
        print("nightlog network OK")
    with running(exe,"http",path) as port:
        assert wait_for(port,3,0)==rows
        if os.getenv("SHOWCASE_PLAYWRIGHT"):
            print(invoke("node",Path(__file__).with_name("check_browser.cjs"),port,exe,cwd=work))
            assert wait_for(port,4,0)[0]["app"]=="dock"
        print("nightlog restart OK")


if __name__=="__main__":
    run_test("nightlog",test)
