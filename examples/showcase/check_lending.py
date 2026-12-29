"""Exercise recovery across three independent local xlang services."""
from http.client import HTTPConnection
from http.server import BaseHTTPRequestHandler, HTTPServer
import json
import os
from pathlib import Path
import socket
import subprocess
import sys
import tempfile
import threading
import time

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from service_check import HIDDEN, invoke, running


def logged(port, count):
    deadline = time.monotonic()+10
    while True:
        conn = HTTPConnection("127.0.0.1", port, timeout=8)
        try:
            conn.request("GET","/events")
            response = conn.getresponse()
            assert response.status==200
            snapshot = json.loads(response.read())
        finally:
            conn.close()
        if snapshot["last"]==count:
            assert snapshot["dropped"]==0
            return [e["event"] for e in reversed(snapshot["events"])]
        assert time.monotonic()<deadline, snapshot
        time.sleep(.05)


class DropReply(BaseHTTPRequestHandler):
    """Forward a single local call and close only after the ledger replies."""
    def do_POST(self):
        data = self.rfile.read(int(self.headers["Content-Length"]))
        conn = HTTPConnection("127.0.0.1", self.server.rpc, timeout=10)
        try:
            conn.request("POST", self.path, body=data, headers={"Content-Type": "application/json"})
            response = conn.getresponse()
            self.server.receipt = json.loads(response.read())
        finally:
            conn.close()
        self.close_connection = True


def test(xl, work):
    def build(name):
        exe = work / (name + (".exe" if os.name=="nt" else ""))
        entry = HERE / ("lending.xl" if name=="lending" else f"{name}/{name}.xlp")
        invoke(xl,"build",entry,"-o",exe,cwd=work)
        return exe

    desk, mail, watch, client = map(build,("toolcrib","maildrop","nightlog","lending"))
    book, inbox, log = (work / name for name in ("借用.json","邮件.json","日志.json"))

    def send(port, ref="B17", who="小禾", expected=0, endpoint=None):
        args = [client,str(endpoint or rpc),str(port),str(udp),ref,"camera",who]
        result = subprocess.run(args,cwd=work,creationflags=HIDDEN,capture_output=True,timeout=40)
        assert result.returncode==expected, (result.stdout,result.stderr)
        row = json.loads(result.stdout)
        assert row["ref"]==ref and row["logSubmitted"], row
        return row

    def messages():
        return json.loads(invoke(mail,"inbox",inbox,cwd=work))

    # Reserve a port without a listener. The loan must survive unavailable SMTP.
    with running(desk,"http",book) as rpc, running(watch,"http",log) as udp, socket.socket() as offline:
        offline.bind(("127.0.0.1",0))
        assert send(offline.getsockname()[1],expected=3)["state"]=="pending"
        saved = json.loads(invoke(desk,"get",rpc,"B17",cwd=work))["result"]
        assert saved==dict(ref="B17",tool="camera",who="小禾",active=True)
        assert logged(udp,1)==["pending"] and not inbox.exists()
        print("lending pending OK",flush=True)

    with running(desk,"http",book) as rpc, running(watch,"http",log) as udp, running(mail,"smtp",inbox) as smtp:
        result = send(smtp)
        assert result["state"]=="notified" and result["detail"]=="250 stored"
        assert send(smtp)["detail"]=="250 already stored"
        assert send(smtp,who="小溪",expected=2)["state"]=="rejected"
        assert send(smtp,ref="B18",expected=2)["state"]=="rejected"
        rows = messages()
        assert len(rows)==1 and rows[0]["recipients"]==["desk@lab.test"]
        assert "X-Notice-Id: loan-B17" in rows[0]["raw"] and "小禾" in rows[0]["raw"]
        invoke(desk,"close",rpc,"B17",cwd=work)
        assert send(smtp,expected=2)["state"]=="closed" and messages()==rows
        assert logged(udp,6)==["pending","notified","notified","rejected","rejected","closed"]
        print("lending replay OK",flush=True)

    with running(desk,"http",book) as rpc, running(watch,"http",log) as udp, running(mail,"smtp",inbox) as smtp:
        with HTTPServer(("127.0.0.1",0),DropReply) as relay:
            relay.timeout = 15
            relay.rpc = rpc
            thread = threading.Thread(target=relay.handle_request, daemon=True)
            thread.start()
            try:
                row = send(smtp,ref="B18",expected=4,endpoint=relay.server_port)
            finally:
                thread.join(25)
            assert not thread.is_alive()
            assert row["state"]=="unknown" and relay.receipt["result"]["active"]
            assert messages()==rows and logged(udp,7)[-1]=="unknown"
            print("lending lost RPC reply OK",flush=True)
        assert send(smtp,ref="B18")["state"]=="notified"
        assert len(messages())==2 and logged(udp,8)[-1]=="notified"
        print("lending restart OK",flush=True)


if __name__=="__main__":
    if not __debug__:
        raise RuntimeError("Run with assertions enabled")
    compiler = Path(sys.argv[1]).resolve() if len(sys.argv)>1 else HERE.parents[1] / "release/win_x64/xl.exe"
    with tempfile.TemporaryDirectory(prefix="showcase-lending-") as folder:
        test(compiler,Path(folder).resolve())
