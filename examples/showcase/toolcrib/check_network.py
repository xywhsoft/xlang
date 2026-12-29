from concurrent.futures import ThreadPoolExecutor
from http.client import HTTPConnection
import json
from pathlib import Path
import sys

sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
from service_check import encode, invoke, running, run_test


def test(exe, work):
    db = work / "器材借用.json"

    def rpc(payload):
        conn = HTTPConnection("127.0.0.1",port,timeout=12)
        try:
            conn.request("POST","/rpc",payload if isinstance(payload,bytes) else encode(payload),
                         {"Content-Type":"application/json"})
            res = conn.getresponse()
            body = res.read()
            if res.status==204:
                assert not body
                return None
            assert res.status==200, (res.status,body)
            return json.loads(body)
        finally:
            conn.close()

    def request(action,number=1,**params):
        return {"jsonrpc":"2.0","id":number,"method":action,"params":params}

    with running(exe,"http",db) as port:
        assert rpc(b"{")["error"]["code"]==-32700
        assert rpc([])["error"]["code"]==-32600
        assert rpc(request("absent"))["error"]["code"]==-32601
        assert rpc(request("loans.open"))["error"]["code"]==-32602
        assert rpc(request("tools.free",None))["id"] is None
        commands = [request("loans.open",i,ref="a"+str(i),tool="meter",who="借用人"+str(i)) for i in (0,1)]
        with ThreadPoolExecutor(2) as pool:
            results = list(pool.map(rpc,commands))
        assert [r["id"] for r in results]==[0,1]
        wins = [i for i,r in enumerate(results) if "result" in r]
        assert len(wins)==1 and results[1-wins[0]]["error"]["code"]==-32001
        active = commands[wins[0]]
        ref = active["params"]["ref"]
        assert rpc(dict(active,id="again"))["result"]["ref"]==ref
        conflict = dict(active,params=dict(active["params"],who="其他人"))
        assert rpc(conflict)["error"]["message"]=="ref conflict"
        notice = request("loans.open",ref="b",tool="camera",who="乔")
        del notice["id"]
        batch = rpc([notice,request("tools.free","x"),request("loans.get",42,ref="b"),False])
        assert len(batch)==3 and batch[0]["id"]=="x" and batch[0]["result"]["free"]==["tripod"]
        assert batch[1]["id"]==42 and batch[1]["result"]["active"] is True
        assert batch[2]["error"]["code"]==-32600
        notice.update(method="loans.close",params={"ref":"b"})
        assert rpc([notice,notice]) is None
        assert rpc(request("loans.get",ref="b"))["result"]["active"] is False
        print("toolcrib network OK")

    with running(exe,"http",db) as port:
        def run(cmd,*args):
            return json.loads(invoke(exe,cmd,port,*args,cwd=work))["result"]
        assert run("get",ref)["active"] is True
        assert run("close",ref)["active"] is False
        assert not rpc(active)["result"]["active"]
        assert run("open","c","meter","小河")["active"]
        assert run("free")["free"]==["camera","tripod"]
        print("toolcrib restart OK")


if __name__=="__main__":
    run_test("toolcrib",test)
