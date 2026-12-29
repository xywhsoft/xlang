from http.client import HTTPConnection
import json
import os
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from service_check import invoke, run_test, running


def test(exe, work):
    data = work / "叫号.json"

    def request(method, route, status=200, **headers):
        client = HTTPConnection("127.0.0.1", port, timeout=12)
        client.request(method, route, headers=headers)
        reply = client.getresponse()
        assert reply.status == status, (route, reply.status, reply.read(128))
        if route == "/events" and status == 200:
            assert reply.getheader("Content-Type").startswith("text/event-stream")
            assert reply.readline().strip() == b"retry: 1500"
            return reply
        body = reply.read()
        client.close()
        return json.loads(body) if route != "/" else body

    def event(stream, number):
        for _ in range(12):
            line = stream.readline(1024)
            if line.startswith(b"id: "):
                assert int(line[4:]) == number
                payload = json.loads(stream.readline(1024)[6:])
                assert stream.readline(1024) == b"\n" and payload["id"] == number
                return payload
        raise AssertionError("No event")

    def post(route, rev, status=200):
        return request("POST", route, status, **{"X-Revision": str(rev)})

    with running(exe, "http", data) as port:
        assert b"EventSource" in request("GET", "/")
        request("GET", "/events", 400, **{"Last-Event-ID": "bad"})
        with request("GET", "/events") as first, request("GET", "/events") as second:
            assert event(first, 0) == event(second, 0)
            post("/next", 0, 409)
            assert post("/issue", 0)["issued"] == 1
            assert event(first, 1) == event(second, 1)
            post("/issue", 0, 409)
            first.close()
            assert post("/issue", 1)["waiting"] == 2
            assert request("GET","/tickets/002")==dict(id=2,number=2,status="waiting",ahead=1)
            assert request("GET","/tickets/3",404)["status"]=="unknown"
            assert post("/next", 2)["called"] == 1
            assert event(second, 2)["waiting"] == 2 and event(second, 3)["waiting"] == 1
            with request("GET", "/events", **{"Last-Event-ID": "1"}) as resumed:
                assert event(resumed, 2)["issued"] == 2
                assert event(resumed, 3)["called"] == 1
        print("callboard network OK", flush=True)
    with running(exe, "http", data) as port:
        with request("GET", "/events", **{"Last-Event-ID": "999"}) as screen:
            assert event(screen, 3)["waiting"] == 1
            post("/next", 3)
            assert event(screen, 4)["waiting"] == 0
        assert request("GET","/tickets/1")["status"]=="passed"
        assert request("GET","/tickets/2")["status"]=="calling"
        assert request("GET", "/status")["called"] == 2
        if os.getenv("SHOWCASE_PLAYWRIGHT"):
            print(invoke("node", Path(__file__).with_name("check_browser.cjs"), port, cwd=work))
        print("callboard restart OK", flush=True)


if __name__ == "__main__":
    run_test("callboard", test)
