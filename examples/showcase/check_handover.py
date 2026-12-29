"""End-to-end TCP queue + HTTP shipment inbox, with a deliberately lost acknowledgement."""
import json
import os
from pathlib import Path
import runpy
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from service_check import HIDDEN, invoke, running

fixture = runpy.run_path(str(HERE / "outbox/check_network.py"))


def test(xl, work):
    def build(name, entry):
        exe = work / (name + (".exe" if os.name=="nt" else ""))
        invoke(xl,"build",HERE / entry,"-o",exe,cwd=work)
        return exe

    queue = build("dispatch","dispatch/dispatch.xlp")
    inbox = build("outbox","outbox/outbox.xlp")
    worker = build("handover","handover.xl")
    tasks = work / "queue.json"
    events = work / "events.json"
    with running(queue,"tcp",tasks) as tcp, running(inbox,"http",events) as http:
        def send(port, status=0):
            result = subprocess.run([worker,str(tcp),str(port),"north"],cwd=work,
                                    creationflags=HIDDEN,capture_output=True,timeout=40)
            assert result.returncode==status, (result.stdout,result.stderr)
            return json.loads(result.stdout)

        def jobs():
            return json.loads(invoke(queue,"list",tcp,cwd=work))["items"]

        assert send(http)=={"state":"empty"}
        assert json.loads(invoke(queue,"put",tcp,"山路 7 号到站",cwd=work))=={"id":1}
        attempts = []
        with fixture["relay"](http,attempts) as relay:
            first = send(relay.server_port,3)
            assert relay.stored[0]==201
        assert first["op"]=="retry" and first["event"]=="north-1"
        assert jobs()[0]["state"]=="ready"
        assert len(fixture["exchange"](http)[1]["events"])==1
        second = send(http)
        assert second["event"]==first["event"] and second["ticket"]!=first["ticket"]
        assert second["op"]=="done" and jobs()[0]["result"]=="north-1"
        assert send(http)=={"state":"empty"}
        assert attempts==[{"id":"north-1","message":"山路 7 号到站"}]
        print("handover lost reply OK")

        # A different payload under a pre-existing ID must not complete the job.
        assert fixture["exchange"](http,dict(id="north-2",message="reserved"))[0]==201
        invoke(queue,"put",tcp,"different",cwd=work)
        assert send(http,4)["state"]=="rejected"
        assert jobs()[1]["state"]=="ready"
        assert json.loads(invoke(queue,"cancel",tcp,2,cwd=work))=={"cancelled":2}
        print("handover conflict OK")

    with running(queue,"tcp",tasks) as tcp, running(inbox,"http",events) as http:
        assert len(jobs())==1 and jobs()[0]["state"]=="done"
        stored = fixture["exchange"](http)[1]["events"]
        assert [(r["id"],r["message"]) for r in stored]==[("north-1","山路 7 号到站"),("north-2","reserved")]
        print("handover restart OK")


if __name__=="__main__":
    if not __debug__:
        raise RuntimeError("Run with assertions enabled")
    compiler = Path(sys.argv[1]).resolve() if len(sys.argv)>1 else HERE.parents[1] / "release/win_x64/xl.exe"
    with tempfile.TemporaryDirectory(prefix="showcase-handover-") as folder:
        test(compiler,Path(folder).resolve())
