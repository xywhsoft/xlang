"""Run the Windows x64 showcase workflows, retaining a local JSON record."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import time
import uuid
import zipfile
import xml.etree.ElementTree as ET

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
SDK = ROOT / "release/win_x64"
XL = SDK / "xl.exe"
APK = SDK / "toolchains/apk"
NAMES = ("dbdesk", "journal", "assistant", "office", "ledger", "circuit", "tidepost", "xlens", "board", "photodesk", "press", "seat", "dispatch", "weatherhub", "callboard", "parcel", "greenhouse", "stockroom", "finishline", "outbox", "maildrop", "toolcrib", "nightlog")
NETWORK = ("journal", "board", "photodesk", "press", "seat", "dispatch", "weatherhub", "callboard", "parcel", "greenhouse", "stockroom", "finishline", "outbox", "maildrop", "toolcrib", "nightlog")


def digest(file):
    return hashlib.sha256(file.read_bytes()).hexdigest()


def snapshot(name):
    folder = HERE / name
    manifests = list(folder.glob("*.xlp"))
    if len(manifests) != 1 or not (folder / "README.md").is_file():
        raise ValueError("Missing project or README")
    spec = json.loads(manifests[0].read_text(encoding="utf-8-sig"))
    if spec["format"] != "xlang-project-1" or not (folder / spec["entry"]).is_file():
        raise ValueError("Invalid project entry")
    files = spec["ide"]["files"]
    items = {item["path"]: item["kind"] for item in files}
    sources = {f.relative_to(folder).as_posix(): "xlang" if f.suffix == ".xl" else "c"
               for f in folder.rglob("*") if f.suffix in {".xl", ".c"}}
    if len(items) != len(files) or items != sources or len({f["id"] for f in files}) != len(files):
        raise ValueError("Incomplete or duplicate IDE source registration")
    inputs = {f.relative_to(folder).as_posix(): digest(f) for f in sorted(folder.rglob("*"))
              if f.suffix in {".xl", ".xlp", ".c", ".json", ".md", ".ps1", ".cjs", ".py"}}
    if name in ("photodesk", "press"):
        for filename in ("preview.xl", "preview_check.cjs"):
            inputs["../" + filename] = digest(HERE / filename)
    if name in ("dispatch", "weatherhub", "callboard", "parcel", "greenhouse", "stockroom", "finishline", "outbox", "maildrop", "toolcrib", "nightlog"):
        inputs["../service_check.py"] = digest(HERE / "service_check.py")
    if name in ("callboard", "parcel", "finishline", "outbox", "toolcrib", "nightlog"):
        inputs["../local_http.xl"] = digest(HERE / "local_http.xl")
    if name == "seat":
        inputs["../../network/store.xl"] = digest(folder / "../../network/store.xl")
    if name == "journal":
        for dep in ("accounts", "admin", "attachments", "client", "store", "wire"):
            key = f"../../network/{dep}.xl"
            inputs[key] = digest(folder / key)
    return inputs


class Run:
    def __init__(self, args, scratch):
        self.args = args
        self.out = scratch
        self.report = scratch.parent / ("xlang-showcase-" + uuid.uuid4().hex + ".json")
        self.env = dict(os.environ, XLANG_HOME=str(SDK), XL_SHOWCASE_WORK=str(scratch), PYTHONUTF8="1")
        self.env["SHOWCASE_PLAYWRIGHT"] = args.playwright
        self.env["XCDP_BROWSER"] = args.browser
        self.env["PATHEXT"] = ".EXE;" + self.env.get("PATHEXT", "")
        self.record = {"platform": "Windows x64", "androidDeviceTested": False, "projects": {},
                       "runner": digest(Path(__file__))}
        self.tools = [XL, SDK / "xlc.dll", SDK / "xlangs.exe"]
        self.record["sdk"] = {item.name: digest(item) for item in self.tools}

    def save(self):
        self.report.write_text(json.dumps(self.record, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")

    def step(self, title, cmd, *markers, timeout=900):
        print("  " + title, flush=True)
        start = time.monotonic()
        result = subprocess.run([str(arg) for arg in cmd], env=self.env, cwd=ROOT,
                                stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                timeout=timeout, creationflags=subprocess.CREATE_NO_WINDOW)
        text = result.stdout.decode("utf-8", errors="replace")
        missing = [token for token in markers if token not in text]
        row = {"step": title, "exit": result.returncode, "markers": list(markers),
               "missing": missing, "seconds": round(time.monotonic() - start, 2)}
        self.current["steps"].append(row)
        self.save()
        if result.returncode or missing:
            print(text[-2400:], flush=True)
            raise RuntimeError(f"{title} exit {result.returncode}, missing {missing}")
        return text

    def script(self, title, name, mode, *markers, extra=(), timeout=1200):
        return self.step(title, ["powershell.exe", "-NoProfile", "-NonInteractive", "-ExecutionPolicy", "Bypass",
                                "-File", self.source / name, mode, *extra], *markers, timeout=timeout)

    def dbdesk(self):
        self.step("SQLite and CSV", [XL, "run", self.source / "check.xl"], "dbdesk filter OK", "column filter OK", "dbdesk JSONL OK", "dbdesk storage OK")
        self.step("XUI transaction preview", [XL, "run", self.source / "dbdesk.xlp", "--", "check"],
                  "dbdesk UI OK")

    def journal(self):
        packages = SDK / "examples/network/.xlang/pm/blog.xlp/win_x64"
        if not (packages / "xs/xlang.package.json").is_file():
            raise FileNotFoundError("Prepare the locked network packages first with tools/network_sdk.py")
        project = self.source / "journal.xlp"
        self.step("Article editions", [XL, "run", self.source / "check_posts.xl", "--extlibs", packages],
                  "journal editions OK")
        self.step("Four HTTP sessions", [XL, "run", project, "--extlibs", packages, "--", "check"],
                  "journal feed OK", "edition API OK", "edition filters OK", "journal HTTP OK")
        self.step("Chrome publication workflow", ["node", self.source / "check_browser.cjs", project,
                  self.args.browser, self.args.playwright], "journal browser OK")

    def assistant(self):
        self.script("Knowledge, MCP, streaming and XUI", "ink.ps1", "Check",
                    "multi source OK", "shelf OK", "MCP OK", "session OK", "SSE OK", "recall OK", "source filter OK", "Ink UI OK")

    def office(self):
        dest = self.out / "office"
        self.script("Excel, PDF, OCR, Chrome and offline fallback", "office.ps1", "Check",
                    "orders OK 9", "proofs OK", "review workbook OK", "review reasons OK", "unit totals OK", "reason totals OK", "receipt workbook OK", "office OK", "Office fallback OK",
                    extra=["-Python", self.args.python, "-Browser", self.args.browser, "-OutputFolder", dest])
        for sub, counts in [("results", (2, 7)), ("unavailable", (0, 9))]:
            report = json.loads((dest / sub / "report.json").read_text(encoding="utf-8-sig"))
            if (report["accepted"], report["held"]) != counts or len(report["rows"]) != 9:
                raise ValueError(f"Unexpected receipt totals in {sub}")
            groups = {}
            for item in report["rows"]:
                if not item["receipt"]:
                    reason = item["reason"]
                    group = groups.setdefault(reason, {"message": reason, "lines": [], "units": 0, "invalid": 0})
                    group["lines"].append(item["row"])
                    raw = item["units"]
                    if 1 <= len(raw) <= 8 and raw.isascii() and raw.isdigit() and int(raw) > 0:
                        group["units"] += int(raw)
                    else:
                        group["invalid"] += 1
            if report["reasons"] != list(groups.values()):
                raise ValueError("Grouped review reasons differ from held rows")
            with zipfile.ZipFile(dest / sub / "review.xlsx") as book:
                sheet = ET.fromstring(book.read("xl/worksheets/sheet1.xml"))
                rows = sheet.findall(".//{*}row")[1:]
                held = [item for item in report["rows"] if not item["receipt"]]
                if len(rows) != counts[1] or sheet.find(".//{*}f") is not None:
                    raise ValueError("Invalid review workbook")
                for row, original in zip(rows, held):
                    cells = [cell.findtext(".//{*}t", "") for cell in row]
                    if cells != [str(original[k]) for k in ("code", "units", "proof", "row", "reason", "observed")]:
                        raise ValueError(f"Review row {original['row']} differs from the report")

            registered = dest / sub / "registered.xlsx"
            if registered.exists() != bool(counts[0]):
                raise ValueError("Receipt workbook presence differs from accepted total")
            if counts[0]:
                with zipfile.ZipFile(registered) as book:
                    sheet = ET.fromstring(book.read("xl/worksheets/sheet1.xml"))
                rows = sheet.findall(".//{*}row")
                if len(rows) != counts[0]+1 or sheet.find(".//{*}f") is not None:
                    raise ValueError("Invalid receipt workbook")
                if rows[0][4].findtext(".//{*}t") != "登记回执":
                    raise ValueError("Wrong receipt heading")
                accepted = [item for item in report["rows"] if item["receipt"]]
                values = [[cell.findtext(".//{*}t", "") for cell in row] for row in rows[1:]]
                if values != [[str(item[k]) for k in ("code", "units", "proof", "row", "receipt", "observed")]
                              for item in accepted]:
                    raise ValueError("Receipt workbook differs from the report")

    def ledger(self):
        self.script("SQLite sync and responsive UI", "ledger.ps1", "Check",
                    "sync OK 10", "budget OK", "daily allowance OK", "expense share OK", "budget pace OK", "expense order OK", "invalid packets OK 15", "pages OK 301", "ledger OK", "ledger UI OK")
        self.script("Isolated clipboard", "ledger.ps1", "Clipboard", "ledger clipboard OK")
        apk = self.args.apk
        if not apk:
            log = self.script("Build ARM64 APK", "ledger.ps1", "Android", timeout=2400)
            apk = Path(next(s.strip() for s in reversed(log.splitlines()) if s.strip().endswith(".apk")))
        self.current["apk"] = {"file": apk.name, "sha256": digest(apk)}
        tools = APK / "android-sdk/build-tools/35.0.1"
        self.step("Android v2 and v3", [APK / "java/bin/java.exe", "-jar", tools / "lib/apksigner.jar",
                  "verify", "--verbose", apk], "APK Signature Scheme v2): true", "APK Signature Scheme v3): true")
        self.step("Android 16 KiB alignment", [tools / "zipalign.exe", "-c", "-P", "16", "4", apk])
        manifest = self.step("Native activity", [tools / "aapt.exe", "dump", "xmltree", apk, "AndroidManifest.xml"],
                             "org.xlang.showcase.ledger", "android.app.NativeActivity", "android.intent.action.MAIN",
                             "android.intent.category.LAUNCHER", "月笺")
        if "android.permission.INTERNET" in manifest:
            raise ValueError("Unexpected network permission")
        with zipfile.ZipFile(apk) as archive:
            so = archive.read("lib/arm64-v8a/libmain.so")
            if so[:6] != b"\x7fELF\x02\x01" or so[18:20] != b"\xb7\x00" or b"ANativeActivity_onCreate" not in so:
                raise ValueError("Missing ARM64 native entry")
            for name in ["NotoSansMonoCJKsc-Regular.otf", "LICENSE", "COPYRIGHT.txt", "source.json"]:
                if archive.read("assets/" + name) != (SDK / "data/fonts" / name).read_bytes():
                    raise ValueError(f"Incorrect asset: {name}")

    def circuit(self):
        # Preserve the .xl relative imports without touching an existing app or its saves.
        sample = self.out / "examples/showcase/circuit"
        shutil.copytree(self.source, sample, ignore=shutil.ignore_patterns(".xlang*", "__pycache__"))
        self.step("Board, cross-process restore and five views",
                  [sys.executable, "-I", "-B", "-X", "utf8", sample / "prepare.py", "all"],
                  "board OK", "resume OK", "measure OK", "pulse runs OK", "known high share OK", "sample gaps OK", "short pulse OK", "pulse UI OK", "Five distinct", timeout=3900)
        actual = json.loads((self.out / "build/showcase/circuit/inputs.json").read_text())
        expected = json.loads((self.source / "tested-inputs.json").read_text())
        self.current["sameDemo2Inputs"] = actual == expected
        self.current["demo2"] = actual

    def tidepost(self):
        self.script("Eight routes, mod, rollback and nine views", "build.ps1", "All",
                    "replay OK", "redo OK", "replay seek OK", "delivery replay OK", "route forecast OK", "switch OK", "save OK", "rollback OK", "tidepost OK", "tidepost UI OK",
                    "Nine distinct sea views OK", timeout=2100)

    def board(self):
        self.step("Board revisions and storage", [XL, "run", self.source / "check.xl"], "claim OK", "release OK", "board revisions OK")
        self.step("Two WebSocket clients and stale edits", ["node", self.source / "check_browser.cjs",
                  XL, self.args.browser, self.args.playwright], "board protocol OK", "board browser OK")

    def photodesk(self):
        self.step("Thumbnails, copies and visual matches", [XL, "run", self.source / "check.xl"], "photo scan OK")
        self.step("Offline photo selection and original export", ["node", self.source / "check_browser.cjs",
                  XL, self.args.browser, self.args.playwright], "photo browser OK", "photo selection OK", "HTTP preview OK", timeout=1200)

    def press(self):
        self.step("Markdown references and diagnostics", [XL, "run", self.source / "check.xl"], "press links OK")
        self.step("Portable manual, offline search and print", ["node", self.source / "check_browser.cjs",
                  XL, self.args.browser, self.args.playwright], "press browser OK", "reader bookmarks OK", "HTTP preview OK", timeout=1200)

    def seat(self):
        packages = SDK / "examples/network/.xlang/pm/blog.xlp/win_x64"
        self.step("Seat transactions and restart", [XL, "run", self.source / "check.xl",
                  "--extlibs", packages], "seat calendar OK", "seat move OK")
        self.step("Two HTTP clients competing for one desk", ["node", self.source / "check_browser.cjs",
                  XL, self.args.browser, self.args.playwright], "seat contention OK", "seat browser OK")

    def dispatch(self):
        self.step("Lease expiry and durable receipts", [XL, "run", self.source / "check.xl"], "dispatch lease OK", "dispatch renew OK")
        self.step("TCP framing, disconnect and restart",
                  [sys.executable, "-I", "-B", "-X", "utf8", self.source / "check_network.py", XL],
                  "dispatch TCP OK", "dispatch restart OK", timeout=1100)

    def weatherhub(self):
        self.step("Rain windows, duplicate and late readings", [XL, "run", self.source / "check.xl"], "rain window OK", "rain history OK")
        self.step("UDP replies to two senders and restart",
                  [sys.executable, "-I", "-B", "-X", "utf8", self.source / "check_network.py", XL],
                  "weather UDP OK", "weather restart OK", timeout=1100)

    def service(self, unit, transport, name):
        self.step(unit, [XL, "run", self.source / "check.xl"], name + " model OK")
        markers = [name + " network OK", name + " restart OK"]
        if name in ("callboard", "parcel", "finishline", "nightlog"):
            markers.append(name + " browser OK")
        self.step(transport, [sys.executable, "-I", "-B", "-X", "utf8",
                  self.source / "check_network.py", XL], *markers, timeout=1200)

    def callboard(self):
        self.service("Ticket queue and event history", "SSE subscribers and reconnect", "callboard")

    def parcel(self):
        self.service("Resumable file segments", "HTTP upload offsets, ranges and restart", "parcel")

    def greenhouse(self):
        self.service("Topic filters and retained readings", "MQTT 3.1.1 devices and subscriptions", "greenhouse")

    def stockroom(self):
        self.service("Inventory and atomic transfers", "RESP2 pipelines and concurrent stock checks", "stockroom")

    def finishline(self):
        self.service("Race timing and ranking", "Binary UDP timing and live HTTP standings", "finishline")

    def outbox(self):
        self.service("Persistent delivery and deduplication", "HTTP webhook retries and lost acknowledgements", "outbox")

    def maildrop(self):
        self.service("SMTP envelope and mailbox", "SMTP clients, dot transparency and recovery", "maildrop")

    def toolcrib(self):
        self.service("Loan ledger and batch calls", "JSON-RPC notifications, retries and conflicting loans", "toolcrib")

    def nightlog(self):
        self.service("Syslog records and bounded history", "UDP events and HTTP log viewer", "nightlog")

    def xlens(self):
        exe = self.out / "xlens.exe"
        self.step("Compile CLI", [XL, "build", self.source / "xlens.xlp", "-o", exe])
        self.current["stats"] = {}
        for name in NAMES:
            project, = (HERE / name).glob("*.xlp")
            listed = json.loads(project.read_text(encoding="utf-8-sig"))["ide"]["files"]
            self.step(f"Read {name} manifest", [exe, "info", project],
                      *(f'+ {item["path"]}' for item in listed))
            inventory = json.loads(self.step(f"Inventory {name} sources", [exe, "inventory", project]))
            if inventory["ok"] is not True or inventory["sources"] != len(listed):
                raise ValueError(f"Incorrect inventory for {name}")
            stats = json.loads(self.step(f"Count {name} source lines", [exe, "stats", project]))
            counts = {"xlang": 0, "c": 0, "lines": 0, "nonblank": 0}
            files = []
            for item in listed:
                path = project.parent / item["path"]
                text = path.read_text(encoding="utf-8-sig")
                lines = text.split("\n")
                if not lines[-1]:
                    lines.pop()
                used = sum(bool(line.strip()) for line in lines)
                counts[item["kind"]] += 1
                counts["lines"] += len(lines)
                counts["nonblank"] += used
                files.append({"file": item["path"], "lines": len(lines), "nonblank": used})
            if stats["files"] != files or any(stats[key] != value for key, value in counts.items()):
                raise ValueError(f"Incorrect line counts for {name}")
            self.current["stats"][name] = counts
        self.step("Project, compiler, LSP and plugin", [XL, "run", self.source / "verify.xl", "--", exe, SDK],
                  "project OK", "inventory OK", "project stats OK", "batch OK", "API OK", "run and build OK", "LSP OK", "plugin OK", "xlens OK")

    def verify(self, name):
        self.source = HERE / name
        self.current = {"passed": False, "steps": []}
        self.record["projects"][name] = self.current
        print(name, flush=True)
        try:
            self.current["inputs"] = snapshot(name)
            getattr(self, name)()
            if self.current["inputs"] != snapshot(name):
                raise RuntimeError("Inputs changed during verification")
            self.current["passed"] = True
        except Exception as exc:
            self.current["error"] = str(exc)
            print(str(exc), flush=True)
        self.save()
        print("  PASS" if self.current["passed"] else "  FAILED", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    selection = parser.add_mutually_exclusive_group()
    selection.add_argument("--only", nargs="+", choices=NAMES, default=NAMES)
    selection.add_argument("--network", action="store_true", help="Verify the sixteen local network services")
    parser.add_argument("--browser", default=os.getenv("XCDP_BROWSER", r"C:\Program Files\Google\Chrome\Application\chrome.exe"))
    parser.add_argument("--python", default=os.getenv("OFFICE_PYTHON", shutil.which("python.exe") or sys.executable))
    parser.add_argument("--playwright", default="playwright", help="Node module name or absolute path")
    parser.add_argument("--apk", type=Path, help="Verify a specified APK instead of rebuilding")
    args = parser.parse_args()
    if args.network:
        args.only = NETWORK
    if args.apk:
        args.apk = args.apk.resolve(strict=True)
    with tempfile.TemporaryDirectory(prefix="xlang-showcase-") as work:
        audit = Run(args, Path(work).resolve())
        print(audit.report, flush=True)
        audit.record["selected"] = [name for name in NAMES if name in args.only]
        for name in NAMES:
            if name in args.only:
                audit.verify(name)
    stable = audit.record["sdk"] == {item.name: digest(item) for item in audit.tools}
    audit.record["sdkStable"] = stable
    audit.record["runnerStable"] = audit.record["runner"] == digest(Path(__file__))
    audit.record["passed"] = (stable and audit.record["runnerStable"]
                              and list(audit.record["projects"]) == audit.record["selected"]
                              and all(r["passed"] for r in audit.record["projects"].values()))
    audit.save()
    print(audit.report, flush=True)
    return 0 if audit.record["passed"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
