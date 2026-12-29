"""Exercise a durable sender against real receiver failures and a lost HTTP reply."""
from contextlib import contextmanager
from http.client import HTTPConnection
from http.server import BaseHTTPRequestHandler, HTTPServer
import json
from pathlib import Path
import subprocess
import sys
from threading import Thread

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from service_check import HIDDEN, encode, invoke, running, run_test


def exchange(port, event=None):
    conn = HTTPConnection("127.0.0.1", port, timeout=10)
    try:
        if event is None:
            conn.request("GET", "/events")
        else:
            conn.request("POST", "/hooks/shipment", encode(event), {"Content-Type":"application/json"})
        reply = conn.getresponse()
        return reply.status, json.loads(reply.read())
    finally:
        conn.close()


@contextmanager
def relay(destination, received):
    class Relay(BaseHTTPRequestHandler):
        def log_message(self, *args):
            pass

        def do_POST(self):
            event = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
            received.append(event)
            if len(received) == 1:
                # The receiver stores the shipment, but the sender never sees its reply.
                code, receipt = exchange(destination, event)
                self.server.stored = (code, receipt)
                self.close_connection = True
                return
            elif len(received) == 2:
                code, receipt = 503, {"error":"try later"}
            elif len(received) == 3:
                code, receipt = 200, {"id":"unrelated","status":"accepted"}
            else:
                code, receipt = exchange(destination, event)
            data = encode(receipt)
            self.send_response(code)
            self.send_header("Content-Length", str(len(data)))
            self.end_headers()
            self.wfile.write(data)

    with HTTPServer(("127.0.0.1",0),Relay) as server:
        child = Thread(target=server.serve_forever,daemon=True)
        child.start()
        try:
            yield server
        finally:
            server.shutdown()
            child.join(timeout=10)


def test(exe, work):
    inbox = work / "收件.json"
    outbox = work / "发件.json"
    event = {"id":"p17","message":"包裹已到站"}

    def pending(port):
        result = subprocess.run([exe,"flush",str(port),outbox],cwd=work,capture_output=True,
                                creationflags=HIDDEN,timeout=45)
        assert result.returncode==3, (result.stdout,result.stderr)
        return json.loads(result.stdout)

    assert invoke(exe,"put",outbox,*event.values(),cwd=work).strip()=="accepted"
    with running(exe,"http",inbox) as port:
        assert exchange(port,{"id":"?","message":"x"})[0]==400
        attempts = []
        with relay(port,attempts) as proxy:
            result = pending(proxy.server_port)
            assert proxy.stored==(201,{"id":"p17","status":"accepted"})
        assert attempts==[event]*3
        assert result["remaining"]==1 and result["events"]==[dict(event,state="queued",attempts=3)]
        assert len(exchange(port)[1]["events"])==1
        print("outbox network OK")
    with running(exe,"http",inbox) as port:
        # Replay the original from disk. A duplicate receipt completes delivery.
        result = json.loads(invoke(exe,"flush",port,outbox,cwd=work))
        assert result["remaining"]==0 and result["events"]==[dict(event,state="sent",attempts=4)]
        assert json.loads(invoke(exe,"flush",port,outbox,cwd=work))==result
        assert exchange(port,dict(event,message="其他内容"))[0]==409
        assert exchange(port)[1]["events"]==[dict(event,state="received",attempts=0)]
        assert exchange(port,{"id":"p18","message":"已签收"})[0]==201
        invoke(exe,"put",outbox,"p18","已出库",cwd=work)
        rejected = pending(port)
        assert rejected["events"][1]["state"]=="rejected" and rejected["events"][1]["attempts"]==1
        assert pending(port)==rejected
        invoke(exe,"retry",outbox,"p18",cwd=work)
        assert json.loads(invoke(exe,"list",outbox,cwd=work))[1]["state"]=="queued"
        invoke(exe,"put",outbox,"p19","优先通知",cwd=work)
        result = json.loads(invoke(exe,"flush",port,outbox,"p19",cwd=work))
        assert result["remaining"]==0
        assert [(e["state"],e["attempts"]) for e in result["events"]][1:]==[("queued",1),("sent",1)]
        assert exchange(port)[1]["events"][-1]["id"]=="p19"
        before = outbox.read_bytes()
        missing = subprocess.run([exe,"flush",str(port),outbox,"absent"],cwd=work,creationflags=HIDDEN,timeout=30)
        assert missing.returncode==2 and outbox.read_bytes()==before
        print("outbox restart OK")


if __name__=="__main__":
    run_test("outbox",test)
