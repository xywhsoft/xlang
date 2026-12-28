"""Build XCRON expression, calendar and scheduler providers."""

import hashlib
import json
import os
import re
import subprocess

from check_xjwt import ROOT, run, sha256
from inventory_xrt_extlibs import BASELINE, DEFAULT_OUT, inventory, render
from snapshot_xrt_extlibs import read_blobs
from stage_xrt_native import build as build_provider, run_cli
from xrt_declaration_probe import declaration_probe, field_layout, single


PACKAGE = ROOT / "lib/bindings/xcron"
PUBLIC = {
    "xcronExpressionCompile": ("Cron.compile", "Cron.diagnose"),
    "xcronCalendarMatch": ("Calendar.matches",), "xcronCalendarMatchCivil": ("Calendar.matchesCivil",),
    "xcronCalendarNext": ("Calendar.next",), "xcronCalendarNextCivil": ("Calendar.nextCivil",),
    "xcronCalendarCursorInit": ("Calendar.cursor", "CalendarCursor.reset"),
    "xcronCalendarCursorInitCivil": ("Calendar.cursorCivil", "CalendarCursor.resetCivil"),
    "xcronCalendarCursorStep": ("CalendarCursor.step",), "xcronCalendarCursorStepCivil": ("CalendarCursor.stepCivil",),
    "xcronSchedulerCreate": ("Scheduler.open",), "xcronSchedulerDestroy": ("Scheduler.close",),
    "xcronSchedulerAdd": ("Scheduler.add", "Scheduler.addPrepared"), "xcronSchedulerRemove": ("Scheduler.remove",),
    "xcronSchedulerPoll": ("Scheduler.poll",), "xcronSchedulerWait": ("Scheduler.wait",),
    "xcronSchedulerWake": ("Scheduler.wake", "Scheduler.wakeHandle", "WakeHandle.signal"),
}
# These two provider-private helpers are not XRT product APIs.
ACCESSORS = {"xl6XcronNextSlotV1", "xl6XcronSlotLiveV1"}
INTERNAL = {"xcronCalendar" + key for key in ("PartsMatch", "Search", "ValidateExpression", "ValueInit", "ValueStep")}
IMPORTS = sorted(["__xrtEventWaiterWaitUntil", "__xrtNowWithSubMs", "xrtCalloc", "xrtDateTime", "xrtDaysInMonth",
                  "xrtEventInit", "xrtEventSet", "xrtEventTryWait", "xrtEventUnit", "xrtEventWait",
                  "xrtEventWaiterInit", "xrtEventWaiterUnit", "xrtFree", "xrtMalloc", "xrtNow",
                  "xrtSetErrorInfo", "xrtTimer", "xrtTimeSplit"])
CORE = {"xstrview": ["Data", "Size"],
        "xdatetime": "Year Month Day Hour Minute Second Millisecond Offset Weekday YearDay IsDST".split()}


def mapping(table):
    language = "\n".join((PACKAGE / f"src/{part}.xl").read_text(encoding="utf8") for part in ("calendar","scheduler"))
    constants, methods = {}, {}
    owner = None
    for line in language.splitlines():
        if line == "export const int64 WAIT_FOREVER = -1":
            continue
        if line.startswith("export const "):
            match = re.fullmatch(r"export const (c_u?int) (XCRON_\w+) = (-?\d+)", line)
            if not match:
                raise ValueError(f"invalid XCRON declaration {line}")
            kind, name, value = match.groups()
            if name in constants or kind != ("c_uint" if name in table["macros"] else "c_int"):
                raise ValueError(f"invalid XCRON constant {name}")
            constants[name] = int(value)
        if line.startswith("export ") and " class " in line:
            owner = line.split(" class ")[1].split()[0]
        if owner and line.startswith("    ") and "extern " in line:
            key = owner + "." + line.split(" func ")[1].split("(")[0]
            if key in methods:
                raise ValueError(f"duplicate XCRON method {key}")
            methods[key] = line.strip()
    expected = table["macros"].keys() | table["enumerators"].keys()
    if expected != constants.keys() or len(constants) != 39:
        raise ValueError("unexpected XCRON language constants")
    rows = {name: dict(c=single(table["functions"][name]), methods=[methods.pop(k) for k in names])
            for name, names in PUBLIC.items()}
    if set(methods) != {"CalendarCursor.close", "WakeHandle.close", "PreparedCallback.open", "PreparedCallback.close"}:
        raise ValueError("unexpected XCRON language methods")
    return rows, constants


def reject_changes(code, flags, env, out):
    changes = {
        "signature": ("bool expected_xcronExpressionCompile", "int expected_xcronExpressionCompile"),
        "callback": ("void (*expected_xcroncallback)", "int (*expected_xcroncallback)"),
        "bitmap": ("uint64 Fields[XCRON_FIELD_COUNT]", "uint32 Fields[XCRON_FIELD_COUNT]"),
        "cursor": ("uint8 Storage[XCRON_CALENDAR_CURSOR_BYTES]", "uint8 Storage[16]"),
        "status": ("expected_XCRON_CALENDAR_ERROR=-1", "expected_XCRON_CALENDAR_ERROR=-2"),
        "macro": ("SAME((long long)XCRON_SEARCH_EXCLUSIVE, 1);", "SAME((long long)XCRON_SEARCH_EXCLUSIVE, 2);"),
    }
    result = {}
    for key, (original, modified) in changes.items():
        if original not in code:
            raise ValueError(f"missing XCRON control {key}")
        path = out / (key + ".c")
        path.write_bytes(code.replace(original, modified, 1).encode())
        proc = subprocess.run([*flags, "-fsyntax-only", path], cwd=out, env=env, capture_output=True, timeout=120)
        (out / (key + ".log")).write_bytes(proc.stderr)
        if not proc.returncode or b"static assertion failed" not in proc.stderr:
            raise ValueError(f"wrong failure for XCRON control {key}")
        result[key] = dict(input=sha256(path), diagnostic=hashlib.sha256(proc.stderr).hexdigest())
    return result


def audit(xrt, sdk, out):
    out.mkdir(parents=True)
    baseline = json.loads(BASELINE.read_bytes())
    ref = baseline["revision"]
    spec = baseline["products"]["xcron"]
    decl, impl = spec["declarationHeader"], spec["implementationHeader"]
    items = [decl, impl, baseline["rootLicense"], *spec["licenses"]]
    blobs = read_blobs(xrt, ref, sorted({"single/xrt.h", *(v["path"] for v in items)}))
    for item in items:
        if hashlib.sha256(blobs[item["path"]]).hexdigest() != item["sha256"]:
            raise ValueError(f"stale XCRON input {item['path']}")
    if sha256(PACKAGE / "vendor/xcron.h") != impl["sha256"]:
        raise ValueError("stale XCRON implementation")
    manifest = json.loads((PACKAGE / "xlang.package.json").read_bytes())
    if (manifest["version"], manifest["abiVersion"], manifest["dependencies"]) != ("1.0.0", "1", []):
        raise ValueError("unexpected XCRON package identity")
    table = dict(product="xcron", revision=ref, header=decl, **inventory(blobs[decl["path"]].decode()))
    path = out / "inventory.json"
    path.write_bytes(render(table))
    index = json.loads(DEFAULT_OUT.read_bytes())
    if index["revision"] != ref or sha256(path) != index["products"]["xcron"]["inventorySha256"]:
        raise ValueError("stale XCRON inventory")
    if table["functions"].keys() != PUBLIC.keys():
        raise ValueError("unexpected XCRON API")
    functions, constants = mapping(table)
    modules = manifest["artifact"]["xrtModules"]
    if modules != ["XRT_MODULE_CORE", "XRT_MODULE_TIME", "XRT_MODULE_TIME_LOCAL", "XRT_MODULE_ATOMIC", "XRT_MODULE_WAIT", "XRT_MODULE_EVENT_WAITER"]:
        raise ValueError("unexpected XCRON modules")
    host = ROOT / "src/runtime/xl6_host_xrt_symbols.h"
    allowed = set(re.findall(r"^XL6_HOST_XRT_SYMBOL\((\w+)\)$", host.read_text(encoding="utf8"), re.M))
    if not set(IMPORTS) <= allowed:
        raise ValueError("the host cannot supply all XCRON imports")

    code = declaration_probe(table, constants, include='#include "xlang_xcron.h"', api="XCRON_API")
    abi = out / "abi.c"
    abi.write_bytes(code.encode())
    upstream = out / "upstream"
    upstream.mkdir()
    (upstream / "xrt.h").write_bytes(blobs["single/xrt.h"])
    env = dict(os.environ, LC_ALL="C")
    objects = {}
    for target, headers in (("upstream", upstream), ("sdk", sdk)):
        flags = ["gcc", "-std=gnu11", "-O2", "-Wall", "-Wextra", "-Werror", "-I", headers,
                 "-I", PACKAGE / "include", "-I", sdk, *("-D" + module for module in modules)]
        complete = flags
        run([*complete, "-fsyntax-only", abi], out, env)
        if target == "sdk":
            negative = reject_changes(code, complete, env, out)
        obj = out / (target + ".o")
        run([*flags, "-c", PACKAGE / "native/xcron.c", "-o", obj], out, env)
        symbols = run(["nm", "-g", obj], out, env)
        defined = set(re.findall(r"^\w+\s+T\s+(\S+)$", symbols, re.M))
        needed = set(re.findall(r"^\s*U\s+(?:__imp_)?(\S+)$", symbols, re.M))
        if defined != PUBLIC.keys() | INTERNAL | ACCESSORS or sorted(s for s in needed if s.startswith(("__xrt", "xrt"))) != IMPORTS:
            raise ValueError(f"unexpected {target} calendar object surface")
        objects[target] = dict(sha256=sha256(obj), other=sorted(needed - set(IMPORTS)))
    fields = {name: [key for key, _ in field_layout(row["fieldDeclarations"])]
              for name, (row,) in table["records"].items() if row["kind"] != "enum"}
    result = dict(revision=ref, sdkSha256=sha256(sdk / "xrt.h"), upstreamXrtSha256=sha256(upstream / "xrt.h"),
                  implementationSha256=impl["sha256"], inventorySha256=sha256(path), probeSha256=sha256(abi),
                  providerAccessors=sorted(ACCESSORS), language=functions, constants=constants, objects=objects,
                  codecFields=fields, negative=negative,
                  codec=dict(internal=sorted(INTERNAL), exports=sorted(PUBLIC.keys() | ACCESSORS), resident=IMPORTS))
    (out / "report.json").write_bytes(render(result))
    return result


def build(package, sdk, host_include, repository, out, *, gcov=False):
    return build_provider(package, sdk, host_include, repository, out, gcov=gcov, product="xcron", audit=audit, core_records=CORE)


if __name__ == "__main__":
    run_cli(__doc__, "xcron", build)
