"""Verify explicit-device HTTP and SOAP interoperability against a loopback test light."""
import argparse
from contextlib import contextmanager
from http.server import BaseHTTPRequestHandler, HTTPServer
import json
from pathlib import Path
import platform
import shutil
import sys
import tempfile
import threading
import xml.etree.ElementTree as ET

from check_ml_extlibs import PLATFORM, ROOT, WINDOWS, XL, archive_package, compiler_identity, sha, tree, verify


BINDING = ROOT / "lib/bindings/upnp"


def build(work):
    package = work / "extlibs/upnp"
    shutil.copytree(BINDING, package)
    return archive_package(package, work)


POWER = "urn:schemas-upnp-org:service:SwitchPower:1"
SOAP = "http://schemas.xmlsoap.org/soap/envelope/"
DEVICE = f"""<?xml version="1.0" encoding="UTF-8"?>
<root xmlns="urn:schemas-upnp-org:device-1-0">
 <specVersion><major>1</major><minor>1</minor></specVersion>
 <device>
  <deviceType>urn:schemas-upnp-org:device:Basic:1</deviceType>
  <friendlyName>测试 &amp; Lamp</friendlyName><UDN>uuid:root</UDN>
  <deviceList><device>
   <deviceType>urn:schemas-upnp-org:device:BinaryLight:1</deviceType>
   <friendlyName>Switch</friendlyName><UDN>uuid:lamp</UDN>
   <serviceList><service>
    <serviceType>{POWER}</serviceType>
    <serviceId>urn:upnp-org:serviceId:SwitchPower.1</serviceId>
    <SCPDURL>power.xml</SCPDURL>
    <controlURL>../control?key=power</controlURL>
    <eventSubURL>/events</eventSubURL>
   </service></serviceList>
  </device></deviceList>
 </device>
</root>"""
ACTIONS = {
    "SetTarget": (["NewTargetValue"], []),
    "GetStatus": ([], ["ResultStatus"]),
    "X_Echo": (["First", "Second"], ["Text"]),
    "X_Wrong": ([], []),
}


def description():
    root = ET.Element("scpd", xmlns="urn:schemas-upnp-org:service-1-0")
    version = ET.SubElement(root, "specVersion")
    ET.SubElement(version, "major").text = "1"
    ET.SubElement(version, "minor").text = "0"
    actions = ET.SubElement(root, "actionList")
    for name, (inputs, outputs) in ACTIONS.items():
        action = ET.SubElement(actions, "action")
        ET.SubElement(action, "name").text = name
        if not inputs and not outputs:
            continue
        arguments = ET.SubElement(action, "argumentList")
        for direction, args in (("in", inputs), ("out", outputs)):
            for item in args:
                arg = ET.SubElement(arguments, "argument")
                ET.SubElement(arg, "name").text = item
                ET.SubElement(arg, "direction").text = direction
                related = {"NewTargetValue": "Target", "ResultStatus": "Status"}.get(item, "Label")
                ET.SubElement(arg, "relatedStateVariable").text = related
    table = ET.SubElement(root, "serviceStateTable")
    for name in ("Target", "Status", "Label"):
        var = ET.SubElement(table, "stateVariable", sendEvents="no")
        ET.SubElement(var, "name").text = name
        ET.SubElement(var, "dataType").text = "string" if name == "Label" else "boolean"
    return ET.tostring(root, encoding="utf-8")


class Lamp(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, *args):
        pass

    def respond(self, data, status=200, chunked=False):
        self.send_response(status)
        self.send_header("Content-Type", 'text/xml; charset="utf-8"')
        self.send_header("Connection", "close")
        if chunked:
            self.send_header("Transfer-Encoding", "chunked")
        else:
            self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        if chunked:
            for start in range(0, len(data), 97):
                part = data[start:start + 97]
                self.wfile.write(f"{len(part):x}\r\n".encode() + part + b"\r\n")
            self.wfile.write(b"0\r\n\r\n")
        else:
            self.wfile.write(data)

    def do_GET(self):
        if self.path == "/desc/device.xml":
            self.server.reads.append("device")
            self.respond(DEVICE.encode("utf-8"))
        elif self.path == "/desc/power.xml":
            self.server.reads.append("scpd")
            self.respond(description(), chunked=True)
        elif self.path == "/redirect":
            self.server.reads.append("redirect")
            self.send_response(302)
            self.send_header("Location", "/desc/device.xml")
            self.send_header("Content-Length", "0")
            self.send_header("Connection", "close")
            self.end_headers()
        else:
            self.server.reads.append("unknown")
            self.respond(b"", 404)

    def do_POST(self):
        size = int(self.headers.get("Content-Length", "0"))
        if self.path not in ("/control?key=power", "/lost") or self.headers.get_content_type() != "text/xml" or not 0 < size < 65536:
            raise ValueError("Unexpected control URL, MIME or length")
        request = ET.fromstring(self.rfile.read(size))
        node = request.find(f"{{{SOAP}}}Body")[0]
        name = node.tag.removeprefix(f"{{{POWER}}}")
        if request.tag != f"{{{SOAP}}}Envelope" or node.tag != f"{{{POWER}}}{name}":
            raise ValueError("Wrong request namespace")
        if self.headers.get("SOAPAction") != f'"{POWER}#{name}"' or [c.tag for c in node] != ACTIONS[name][0]:
            raise ValueError("Wrong SOAPAction or arguments")
        if self.path == "/lost":
            if name != "SetTarget" or node[0].text != "1":
                raise ValueError("Wrong interrupted request")
            self.server.events.append("lost")
            self.close_connection = True
            return
        event = name
        status = 200
        root = ET.Element(f"{{{SOAP}}}Envelope")
        body = ET.SubElement(root, f"{{{SOAP}}}Body")
        if name == "SetTarget" and node[0].text not in ("0", "1"):
            status = 500
            event = "fault"
            fault = ET.SubElement(body, f"{{{SOAP}}}Fault")
            ET.SubElement(fault, "faultcode").text = "Client"
            ET.SubElement(fault, "faultstring").text = "UPnPError"
            detail = ET.SubElement(fault, "detail")
            error = ET.SubElement(detail, "UPnPError", xmlns="urn:schemas-upnp-org:control-1-0")
            ET.SubElement(error, "errorCode").text = "402"
            ET.SubElement(error, "errorDescription").text = "Invalid Args"
        else:
            reply_name = "Other" if name == "X_Wrong" else name
            reply = ET.SubElement(body, f"{{{POWER}}}{reply_name}Response")
            if name == "SetTarget":
                self.server.state = node[0].text
                event += self.server.state
            elif name == "GetStatus":
                ET.SubElement(reply, "ResultStatus").text = self.server.state
            elif name == "X_Echo":
                ET.SubElement(reply, "Text").text = " / ".join(c.text for c in node)
        self.server.events.append(event)
        self.respond(ET.tostring(root, encoding="utf-8"), status)


@contextmanager
def device():
    with HTTPServer(("127.0.0.1", 0), Lamp) as srv:
        srv.reads, srv.events, srv.state = [], [], "0"
        thread = threading.Thread(target=srv.serve_forever, args=(0.05,), daemon=True)
        thread.start()
        try:
            yield srv
        finally:
            srv.shutdown()
            thread.join(5)


def exercise(work, package):
    def prepare(case, source):
        if source.name == "name.xl":
            return ["127.0.0.1", port, "/desc/device.xml"]
        if source.name in ("lost.xl", "service.xl"):
            return [port]
        return []

    with device() as srv:
        port = str(srv.server_address[1])
        tests = verify(package, None, work, prepare=prepare)
    events = ["GetStatus", "SetTarget1", "GetStatus", "fault", "X_Echo", "SetTarget0", "X_Wrong"]
    expected_reads = ["device"] * 2 + ["device", "scpd"] * 2 + ["device", "scpd", "scpd", "redirect"] * 2
    if srv.events != ["lost", "lost"] + events * 2 or srv.reads != expected_reads or srv.state != "0":
        raise RuntimeError(f"Unexpected service traffic: {srv.reads!r} {srv.events!r}")
    return tests, {"provider": "loopback Python HTTPServer and ElementTree", "service": POWER,
                   "events": srv.events, "reads": srv.reads, "finalState": srv.state}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--work", type=Path, required=True)
    parser.add_argument("--verify-rebuild", action="store_true")
    args = parser.parse_args()
    base = args.work.resolve()
    if base.is_relative_to(ROOT) or sys.version_info < (3, 12):
        parser.error("Choose an external work directory and Python 3.12+")
    if not WINDOWS or platform.machine().lower() not in ("amd64", "x86_64"):
        parser.error("Use Windows x64 for the UPnP fixture")
    base.mkdir(parents=True, exist_ok=True)
    work = Path(tempfile.mkdtemp(prefix=f"upnp-{PLATFORM}-", dir=base))
    print(work, flush=True)
    compiler, sources = compiler_identity(), tree(BINDING)
    builders = {name: sha(ROOT / "tools" / name) for name in
                ("check_upnp_extlib.py", "check_ml_extlibs.py", "check_core_extlibs.py")}
    dependency = XL.parent / "extlibs/xml.etree"
    xml = tree(dependency)
    if not xml or json.loads((dependency / "xlang.package.json").read_text(encoding="utf-8-sig"))["version"] != "1.0.0":
        raise ValueError("Need xml.etree 1.0.0")
    archive, package = build(work)
    tests, reference = exercise(work, package)
    report = {
        "name": "upnp", "platform": PLATFORM, "compiler": compiler, "sources": sources, "tests": tests,
        "installed": False, "archive": archive.as_posix(), "archiveSha256": sha(archive),
        "reference": reference, "builders": builders, "dependencies": {"xml.etree": xml},
        "checks": ["check", "JIT", "AOT", "explicit loopback HTTP device, embedded service and chunked SCPD",
                   "SOAP actions, XML escaping, input order, state readback and fault 402",
                   "cached schema, explicit refresh, cross-origin rejection, invalid replies, lost POST and redirects"],
    }
    if args.verify_rebuild:
        other = Path(tempfile.mkdtemp(prefix=f"upnp-{PLATFORM}-repeat-", dir=base))
        second, _ = build(other)
        if sha(archive) != sha(second):
            raise ValueError(f"Rebuild differs: {second}")
        report["rebuild"] = {"archive": second.as_posix(), "archiveSha256": sha(second)}
        report["checks"].append("byte-identical archives built in separate directories")
    if tree(dependency) != xml:
        raise RuntimeError("xml.etree changed during verification")
    if compiler_identity() != compiler or tree(BINDING) != sources:
        raise RuntimeError("Compiler or bindings changed during verification")
    if any(sha(ROOT / "tools" / name) != digest for name, digest in builders.items()):
        raise RuntimeError("Verification tools changed during verification")
    (work / "verification.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(f"Verified {len(tests)} cases in {package}")


if __name__ == "__main__":
    main()
