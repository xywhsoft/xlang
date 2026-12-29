from pathlib import Path
import json
import socket
import sys
import time

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from service_check import encode, invoke, running, run_test


def test(exe, work):
    filename = work / "交接记录.json"
    with running(exe, "tcp", filename) as port:
        def connect():
            return socket.create_connection(("127.0.0.1", port), timeout=15)

        def request(sock, file, **fields):
            sock.sendall(encode(fields) + b"\n")
            return json.loads(file.readline())

        with connect() as producer, producer.makefile("rb") as pf, connect() as worker, worker.makefile("rb") as wf:
            raw = encode({"op":"put", "text":"山间\n小路"})
            cut = raw.index("山".encode()) + 1
            producer.sendall(raw[:cut])
            assert request(worker, wf, op="take") == {"empty":True}
            producer.sendall(raw[cut:] + b'\n{"op":"put","text":"B"}\r\nbad\n')
            assert [json.loads(pf.readline())["id"] for _ in range(2)] == [1, 2]
            assert "error" in json.loads(pf.readline())
            job = request(worker, wf, op="take")
            assert "error" in request(producer, pf, op="renew", id=1, ticket=job["ticket"])
            assert request(worker, wf, op="renew", id=1, ticket=job["ticket"]) == {"ok": True, "leaseMs": 30000}
            assert request(producer,pf,op="cancel",id=1)["error"]=="task in progress"
            assert job["text"] == "山间\n小路"
            assert "error" in request(worker, wf, op="take")
            second = request(producer, pf, op="take")
            assert second["id"] == 2
            assert request(producer, pf, op="retry", id=2, ticket=second["ticket"])["ok"]
            assert "error" in request(producer, pf, op="done", id=1, ticket=job["ticket"], result="x")
            wf.close()
            worker.close()
            for _ in range(100):
                state = request(producer, pf, op="list")
                if state["items"][0]["state"] == "ready":
                    break
                time.sleep(0.02)
            again = request(producer, pf, op="take")
            assert again["id"] == 1 and again["ticket"] != job["ticket"], (job, again, state)
            assert request(producer, pf, op="done", id=1, ticket=again["ticket"], result="完成")["ok"]
            assert "error" in request(producer, pf, op="done", id=1, ticket=again["ticket"], result="重复")
            with connect() as long_line:
                long_line.sendall(b"0"*2049)
                assert b"line too long" in long_line.recv(256)
            assert request(producer,pf,op="cancel",id=1)["error"]=="task already done"
            assert request(producer, pf, op="list")["items"][0]["result"] == "完成"
            assert request(producer, pf, op="take")["id"] == 2
        print("dispatch TCP OK", flush=True)
    with running(exe, "tcp", filename) as port:
        output = invoke(exe, "work", port, cwd=work)
        assert "renewed 30000" in output and "done 2" in output
        result = json.loads(invoke(exe, "list", port, cwd=work))
        assert result["items"][1]["result"] == "字符数 1"
        assert json.loads(invoke(exe, "put", port, "中文", cwd=work))["id"] == 3
        assert "retry 3" in invoke(exe, "retry", port, cwd=work)
        assert json.loads(filename.read_text(encoding="utf8"))["next"] == 4
        assert json.loads(invoke(exe, "cancel", port, 3, cwd=work)) == {"cancelled":3}
    with running(exe, "tcp", filename) as port:
        assert [row["id"] for row in json.loads(invoke(exe,"list",port,cwd=work))["items"]]==[1,2]
        assert json.loads(invoke(exe,"put",port,"再次排队",cwd=work))["id"]==4
        assert json.loads(invoke(exe,"stats",port,cwd=work)) == dict(ready=1, leased=0, done=2, next=4, expiresMs=0)
        print("dispatch restart OK", flush=True)


if __name__ == "__main__":
    run_test("dispatch", test)
