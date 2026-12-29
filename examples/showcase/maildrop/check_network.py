"""Use an independent SMTP library, a split TCP stream and the native sender."""
import json
from pathlib import Path
import smtplib
import socket
import sys

sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
from service_check import invoke, running, run_test


def test(exe, work):
    db = work / "邮箱.json"
    def inbox():
        return json.loads(invoke(exe,"inbox",db,cwd=work))

    with running(exe,"smtp",db) as port:
        with socket.create_connection(("127.0.0.1",port),timeout=15) as slow:
            slow.sendall(b"HELO slow\r\nMAIL FROM:<s@lab.test>\r\nRCPT TO:<r@lab.test>\r\nDATA\r\nlost\r\n.\r")
            with smtplib.SMTP("127.0.0.1",port,local_hostname="demo",timeout=15) as other:
                assert other.ehlo()[0]==250 and other.has_extn("8bitmime")
                assert other.rcpt("x@lab.test")[0]==503
                assert other.mail("q@lab.test")[0]==250
                assert other.rcpt("x@example.invalid")[0]==550
                assert other.rset()[0]==250
                raw = "Subject: desk\r\nX-Notice-Id: A1\r\n\r\n.起点\r\n.\r\nQUIT\r\n".encode()
                assert not other.sendmail("desk@lab.test",["a@lab.test","b@lab.test"],raw)
                assert other.noop()[0]==250
                assert not other.sendmail("desk@lab.test",["a@lab.test","b@lab.test"],raw)
                try:
                    other.sendmail("desk@lab.test",["a@lab.test"],raw)
                    raise AssertionError("same id, different recipients")
                except smtplib.SMTPDataError as error:
                    assert error.smtp_code==554
                assert other.noop()[0]==250
            rows = inbox()
            assert len(rows)==1 and rows[0]["recipients"]==["a@lab.test","b@lab.test"]
            assert rows[0]["raw"].endswith(".起点\n.\nQUIT\n")
        print("maildrop network OK")

    with running(exe,"smtp",db) as port:
        assert len(inbox())==1
        def send():
            return invoke(exe,"send",port,"local@lab.test","B2",".第二份",cwd=work).strip()
        assert send()=="250 stored" and send()=="250 already stored"
        rows = inbox()
        assert len(rows)==2 and rows[1]["raw"].endswith("\n.第二份\n")
        print("maildrop restart OK")


if __name__=="__main__":
    run_test("maildrop",test)
