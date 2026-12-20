"""Check xbot.web source packages and real disposable Chromium profiles."""
import argparse
from contextlib import contextmanager
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import os
from pathlib import Path
import subprocess
import threading
import time

from check_xcdp import BINDINGS, ROOT, XL, browser_path, test_browser, workspace


@contextmanager
def test_site(expected_writes):
    lock = threading.Lock()

    class Site(BaseHTTPRequestHandler):
        def reply(self, status, body, mime):
            try:
                self.send_response(status)
                self.send_header("Content-Type", mime)
                self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                self.wfile.write(body)
            except ConnectionError:
                # Timeouts may close the page with a favicon or request in flight.
                self.close_connection = True

        def do_GET(self):
            path = self.path.split("?", 1)[0]
            if path == "/opener":
                self.reply(200, b"""<!doctype html><title>Opener</title>
                    <button onclick="window.open('/cart?popup=1','_blank')">Open</button>""", "text/html")
                return
            if path == "/frames":
                self.reply(200, b"""<!doctype html><meta charset=utf-8>
                    <style>iframe {margin:45px 55px;border:7px solid black;width:620px;height:440px}
                    #cover {position:fixed; inset:0; background:white}</style>
                    <iframe id="outer" src="/parent"></iframe><div id="cover" hidden></div>""", "text/html")
                return
            if path == "/parent":
                self.reply(200, f"""<!doctype html><meta charset=utf-8>
                    <button onclick="this.textContent='Done'">Outer</button><br>
                    <iframe style="margin:22px 44px;width:390px;height:260px;border:4px solid blue"
                       src="http://localhost:{self.server.server_port}/inside"></iframe>""".encode(), "text/html")
                return
            if path == "/inside":
                self.reply(200, b"""<!doctype html><meta charset=utf-8>
                    <div style="margin:44px"><label>Name<input></label><br>
                    <button onclick="document.querySelector('output').textContent=++window.changes">Add</button>
                    <output>0</output></div><script>window.changes=0;</script>""", "text/html")
                return
            if path == "/redirect":
                self.send_response(302)
                self.send_header("Location", "/cart")
                self.end_headers()
                return
            if path in ("/", "/cart"):
                html = b"""<!doctype html><meta charset=utf-8>
                    <div id=form></div><output data-testid="cart-count">0</output>
                    <script>
                    const panel = document.querySelector('#form');
                    function render(count) {
                      panel.innerHTML = '<button>Save</button><div style="position:fixed;inset:0"></div>';
                      const mask = panel.lastChild;
                      setTimeout(() => panel.firstChild.replaceWith(panel.firstChild.cloneNode(true)), 10);
                      setTimeout(() => mask.remove(), 25 + (count * 37 % 90));
                    }
                    render(0);
                    panel.onclick = async (event) => {
                      if (!event.target.matches('button')) return;
                      const result = await fetch('/api/save?from=button', {method: 'POST'});
                      const data = await result.json();
                      render(data.count);
                      const counter = document.querySelector('output');
                      const next = counter.cloneNode(false);
                      next.textContent = data.count;
                      counter.replaceWith(next);
                    }
                    </script>"""
                if path == "/cart":
                    html = html.replace(b"Save", "加入购物车".encode()).replace(
                        b"<div id=form>", b"<title>Shopping cart</title><div id=form>")
                self.reply(200, html, "text/html")
            else:
                self.reply(404, b"missing", "text/plain")

        def do_POST(self):
            if self.path != "/api/save?from=button":
                self.reply(404, b"missing", "text/plain")
                return
            with lock:
                self.server.writes += 1
                count = self.server.writes
            self.reply(201, json.dumps(dict(count=count)).encode(), "application/json")

        def log_message(self, *args):
            pass

    with ThreadingHTTPServer(("127.0.0.1", 0), Site) as server:
        server.writes = 0
        worker = threading.Thread(target=server.serve_forever, daemon=True)
        worker.start()
        try:
            yield f"http://127.0.0.1:{server.server_port}"
        finally:
            server.shutdown()
            worker.join()
        if server.writes != expected_writes:
            raise AssertionError(f"expected {expected_writes} writes, received {server.writes}")
        print(f"server verified {server.writes} writes", flush=True)


def abrupt_exit(command, env, browser, work):
    mode = "jit" if len(command) > 1 else "aot"
    marker = work / ("pending-" + mode)
    probe = None
    try:
        with test_browser(browser, work / ("crash-" + mode), abrupt=True) as (child, port):
            local = dict(env, XCDP_TEST_PORT=port, XBOT_WEB_PENDING=str(marker))
            probe = subprocess.Popen(command, cwd=ROOT, env=local)
            deadline = time.monotonic() + 180
            while not marker.exists():
                if probe.poll() is not None or child.poll() is not None or time.monotonic() >= deadline:
                    raise AssertionError("test browser or probe lost before pending command")
                time.sleep(.05)
        # The context manager has stopped the test browser while the CDP
        # command is outstanding. No process name or external PID is used.
        if probe.wait(timeout=90):
            raise AssertionError("browser loss was not handled")
    finally:
        if probe is not None and probe.poll() is None:
            probe.kill()
            probe.wait(timeout=30)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--browser", type=Path)
    parser.add_argument("--xl", type=Path, default=XL)
    parser.add_argument("--jit-only", action="store_true")
    parser.add_argument("--sdk", action="store_true", help="test installed packages without a source search path")
    parser.add_argument("--ocr", action="store_true")
    parser.add_argument("--headed", action="store_true", help="exercise the launch probe with a visible window")
    parser.add_argument("--repeat", type=int, default=2, help="cart or context iterations, no retries")
    defaults = ["disconnect", "browser", "device", "locators", "network", "lifecycle", "routing",
                "frames", "popup", "visual", "controls", "interactions", "crash"]
    parser.add_argument("--case", choices=defaults + ["ocr"])
    options = parser.parse_args()
    if options.headed and options.case not in (None, "browser"):
        parser.error("--headed applies to --case browser")
    if not 1 <= options.repeat <= 1000:
        parser.error("--repeat must be in 1..1000")
    browser = None if options.case == "disconnect" else options.browser or browser_path()
    cases = list(defaults)
    if options.ocr:
        cases.append("ocr")
    if options.case:
        cases = [options.case]

    with workspace() as work:
        env = dict(os.environ, XLANG_PACKAGE_PATH=str(BINDINGS),
                   XCDP_BROWSER=str(browser.resolve()) if browser else "", TEMP=str(work), TMP=str(work),
                   TMPDIR=str(work), XBOT_WEB_REPEAT=str(options.repeat),
                   XBOT_WEB_HEADED="1" if options.headed else "0")
        if options.sdk:
            env.pop("XLANG_PACKAGE_PATH", None)

        def run(*args):
            print("+", *args, flush=True)
            executes = len(args) == 1 or args[1] == "run"
            if case == "crash" and executes:
                abrupt_exit(args, env, browser, work)
            elif case == "lifecycle" and executes:
                profile = work / ("profile-jit" if len(args) > 1 else "profile-aot")
                with test_site(0) as origin, test_browser(browser, profile) as (child, port):
                    local = dict(env, XBOT_WEB_ORIGIN=origin, XCDP_TEST_PORT=port, XCDP_TEST_OWNED="yes")
                    subprocess.run(args, cwd=ROOT, env=local, check=True, timeout=180 + 20 * options.repeat)
            elif case in ("network", "routing", "frames", "popup", "interactions") and executes:
                with test_site({"network": options.repeat, "routing": 1, "frames": 0, "popup": 1, "interactions": 0}[case]) as origin:
                    subprocess.run(args, cwd=ROOT, env=dict(env, XBOT_WEB_ORIGIN=origin),
                                   check=True, timeout=180 + 10 * options.repeat)
            else:
                subprocess.run(args, cwd=ROOT, env=env, check=True, timeout=180 + 10 * options.repeat)
            pending = list(work.glob("xbot-web-*"))
            if pending:
                raise RuntimeError(f"browser profiles not released: {pending}")

        for case in cases:
            source = BINDINGS / f"xbot.web/test/{case}.xl"
            if options.sdk:
                # Keep the test outside the source package and its parent search paths.
                target = work / source.name
                target.write_bytes(source.read_bytes())
                source = target
            run(options.xl, "check", source)
            run(options.xl, "run", source)
            if not options.jit_only:
                exe = work / (case + (".exe" if os.name == "nt" else ""))
                run(options.xl, "build", source, "-o", exe)
                run(exe)


if __name__ == "__main__":
    main()
