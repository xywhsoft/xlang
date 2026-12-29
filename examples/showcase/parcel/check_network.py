from http.client import HTTPConnection
from hashlib import sha256
import json
import os
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from service_check import invoke, run_test, running


def test(exe, work):
    folder = work / "文件"
    data = bytes(range(256))*530 + b"\0end"
    route = f"/files/{sha256(data).hexdigest()}/{len(data)}"

    def request(method, status=200, body=None, route=route, **headers):
        conn = HTTPConnection("127.0.0.1", port, timeout=15)
        try:
            conn.request(method, route, body=body, headers=headers)
            response = conn.getresponse()
            payload = response.read()
            assert response.status == status, (method, status, response.status, payload[:140])
            return response.headers, payload
        finally:
            conn.close()

    def put(offset, chunk, code=200):
        response = request("PUT", code, chunk, **{"Upload-Offset":str(offset)})
        return json.loads(response[1])

    with running(exe,"http",folder) as port:
        assert b"Upload-Offset" in request("GET",route="/")[1]
        assert request("HEAD")[0]["Upload-Offset"] == "0"
        assert put(0,data[:65536])["offset"] == 65536
        assert put(0,data[:65536])["offset"] == 65536
        assert put(1,b"x",409)["offset"] == 65536
        assert put(65537,b"x",409)["offset"] == 65536
        request("GET",409)
        request("GET",400,route="/files/not-a-digest/10")
        print("parcel network OK",flush=True)
    with running(exe,"http",folder) as port:
        headers, empty = request("HEAD")
        assert "ETag" not in headers
        assert not empty and headers["Upload-Offset"]=="65536"
        assert headers["Upload-Digest"]==sha256(data[:65536]).hexdigest()
        assert put(65536,data[65536:131072])["offset"]==131072
        assert put(131072,bytes(len(data)-131072),422)["offset"]==131072
        assert put(131072,data[131072:],201)["complete"]
        assert put(131072,data[131072:])["complete"]
        assert request("HEAD")[0]["Content-Length"]==str(len(data))
        assert request("GET")[1]==data
        tag = request("HEAD")[0]["ETag"]
        assert tag == '"' + sha256(data).hexdigest() + '"'
        h, block = request("GET",206,Range="bytes=1-3",**{"If-Range":tag})
        assert h["ETag"] == tag and block == data[1:4]
        for stale in ['"old"', 'W/' + tag]:
            h, whole = request("GET",Range="bytes=1-3",**{"If-Range":stale})
            assert whole == data and "Content-Range" not in h
        print("parcel validator OK",flush=True)
        h, part = request("GET",206,Range="bytes=65534-65539")
        assert h["Content-Range"]==f"bytes 65534-65539/{len(data)}" and part==data[65534:65540]
        assert request("GET",206,Range="bytes=-4")[1]==data[-4:]
        assert request("GET",206,Range="bytes=131072-")[1]==data[131072:]
        for value in ("bytes=4-1","bytes=999999-","bytes=1-3,5-8"):
            assert request("GET",416,Range=value)[0]["Content-Range"]==f"bytes */{len(data)}"
        if os.getenv("SHOWCASE_PLAYWRIGHT"):
            print(invoke("node",Path(__file__).with_name("check_browser.cjs"),port,cwd=work))
        print("parcel restart OK",flush=True)


if __name__=="__main__":
    run_test("parcel",test)
