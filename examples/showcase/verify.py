"""Run the eight Windows x64 showcase workflows, retaining a local JSON record."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import time
import uuid
import zipfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
SDK = ROOT / "release/win_x64"
XL = SDK / "xl.exe"
APK = SDK / "toolchains/apk"
OUT = ROOT / "build/showcase"
NAMES = ("dbdesk", "journal", "assistant", "office", "ledger", "circuit", "tidepost", "xlens")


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
    if name == "journal":
        for dep in ("accounts", "admin", "attachments", "client", "store", "wire"):
            key = f"../../network/{dep}.xl"
            inputs[key] = digest(folder / key)
    return inputs


class Run:
    def __init__(self, args):
        self.args = args
        self.out = OUT / ("verify-" + uuid.uuid4().hex)
        self.out.mkdir(parents=True)
        self.env = dict(os.environ, XLANG_HOME=str(SDK), PYTHONUTF8="1")
        self.env["PATHEXT"] = ".EXE;" + self.env.get("PATHEXT", "")
        self.record = {"platform": "Windows x64", "androidDeviceTested": False, "projects": {},
                       "runner": digest(Path(__file__))}
        self.tools = [XL, SDK / "xlc.dll", SDK / "xlangs.exe"]
        self.record["sdk"] = {item.name: digest(item) for item in self.tools}

    def save(self):
        output = self.out / "results.json"
        output.write_text(json.dumps(self.record, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")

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
        self.step("SQLite and CSV", [XL, "run", self.source / "check.xl"], "dbdesk storage OK")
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
                  "journal HTTP OK")
        self.step("Chrome publication workflow", ["node", self.source / "check_browser.cjs", project,
                  self.args.browser, self.args.playwright], "journal browser OK")

    def assistant(self):
        self.script("Knowledge, MCP, streaming and XUI", "ink.ps1", "Check",
                    "shelf OK", "MCP OK", "session OK", "SSE OK", "Ink UI OK")

    def office(self):
        dest = self.out / "office"
        self.script("Excel, PDF, OCR, Chrome and offline fallback", "office.ps1", "Check",
                    "orders OK 9", "proofs OK", "office OK", "Office fallback OK",
                    extra=["-Python", self.args.python, "-Browser", self.args.browser, "-OutputFolder", dest])
        for sub, counts in [("results", (2, 7)), ("unavailable", (0, 9))]:
            report = json.loads((dest / sub / "report.json").read_text(encoding="utf-8-sig"))
            if (report["accepted"], report["held"]) != counts or len(report["rows"]) != 9:
                raise ValueError(f"Unexpected receipt totals in {sub}")

    def ledger(self):
        self.script("SQLite sync and responsive UI", "ledger.ps1", "Check",
                    "sync OK 10", "invalid packets OK 15", "pages OK 301", "ledger OK", "ledger UI OK")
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
        self.step("Board, cross-process restore and five views",
                  [sys.executable, "-I", "-B", "-X", "utf8", self.source / "prepare.py", "all"],
                  "board OK", "resume OK", "pulse UI OK", "Five distinct", timeout=3900)
        actual = json.loads((OUT / "circuit/inputs.json").read_text())
        expected = json.loads((self.source / "tested-inputs.json").read_text())
        self.current["sameDemo2Inputs"] = actual == expected
        self.current["demo2"] = actual

    def tidepost(self):
        self.script("Eight routes, mod, rollback and nine views", "build.ps1", "All",
                    "switch OK", "save OK", "rollback OK", "tidepost OK", "tidepost UI OK",
                    "Nine distinct sea views OK", timeout=2100)

    def xlens(self):
        exe = self.out / "xlens.exe"
        self.step("Compile CLI", [XL, "build", self.source / "xlens.xlp", "-o", exe])
        for name in NAMES:
            project, = (HERE / name).glob("*.xlp")
            listed = json.loads(project.read_text(encoding="utf-8-sig"))["ide"]["files"]
            self.step(f"Read {name} manifest", [exe, "info", project],
                      *(f'+ {item["path"]}' for item in listed))
        self.step("Project, compiler, LSP and plugin", [XL, "run", self.source / "verify.xl", "--", exe, SDK],
                  "project OK", "API OK", "run and build OK", "LSP OK", "plugin OK", "xlens OK")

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
    parser.add_argument("--only", nargs="+", choices=NAMES, default=NAMES)
    parser.add_argument("--browser", default=os.getenv("XCDP_BROWSER", r"C:\Program Files\Google\Chrome\Application\chrome.exe"))
    parser.add_argument("--python", default=os.getenv("OFFICE_PYTHON", shutil.which("python.exe") or sys.executable))
    parser.add_argument("--playwright", default="playwright", help="Node module name or absolute path")
    parser.add_argument("--apk", type=Path, help="Verify a specified APK instead of rebuilding")
    args = parser.parse_args()
    if args.apk:
        args.apk = args.apk.resolve(strict=True)
    audit = Run(args)
    print(audit.out, flush=True)
    for name in NAMES:
        if name in args.only:
            audit.verify(name)
    stable = audit.record["sdk"] == {item.name: digest(item) for item in audit.tools}
    audit.record["sdkStable"] = stable
    audit.record["passed"] = stable and all(r["passed"] for r in audit.record["projects"].values())
    audit.save()
    print(audit.out / "results.json", flush=True)
    return 0 if audit.record["passed"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
