"""Qualify the XTP 3.0 codec and reader with the full XWS and XRUDP provider set."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess

from check_xhttp_client import verify
from check_xhttp_policy import artifacts
from check_xjwt import ROOT, run, sha256
from inventory_xrt_extlibs import BASELINE, DEFAULT_OUT, inventory, render
from snapshot_xrt_extlibs import read_blobs
from stage_xjwt_dynamic import write_text
from xrt_declaration_probe import declaration_probe, field_layout, single


BINDINGS = ROOT / "lib/bindings"
PACKAGE = BINDINGS / "xtp"
DEPENDENCIES = ("xws", "xrudp")
PEERS = (*DEPENDENCIES, "xtp")
LINK = {
    "xws": ["xrtWsConnBinary", "xrtWsConnProtocol"],
    "xrudp": ["xrtRudpSessionDatagramWrite", "xrtRudpSessionState", "xrtRudpSessionStreamWrite"],
}
CONTRACTS = {"packets": "xtp packet boundaries passed", "params": "xtp table and array passed",
             "allocations": "xtp allocation and retry passed",
             "visit": "xtp single decode, table and array iteration and scoped access passed",
             "visit_failures": "xtp visitor invalid input, exception cleanup and allocation failure guard passed",
             "reader": "xtp reader fragments, pause, record drops and deadlines passed",
             "reader_failures": "xtp reader callback errors, reentry and expiry passed",
             "reader_allocations": "xtp reader allocation rollback and prefix progress passed"}
EXAMPLES = {"limits": "1048576 64 256", "packet": "35 42 true", "table": "true 0\ntrue",
            "array": "true 3", "delivery": "256 5 -1", "iterate": "topic 4\nnote 0",
            "stream": "12 0\nhi\n22 1", "pause": "0 0\n42\n32 1",
            "records": "true\n1 1 1", "deadline": "110\ntrue\ntrue"}
CONTROLS = {"codec_control": ("codec_peer.c", "0")}
CODEC = {
    "xtpCodecConfigInit": ["configInit"],
    "xtpEncodeSize": ["encodeSize", "encodeSizeArray", "encodeSizeTable"],
    "xtpEncode": ["encode", "encodeArray", "encodeTable"],
    "xtpDecode": ["decode", "visit", "FrameView.info"],
    "xtpParamAt": ["paramAt", "FrameView.paramAt"],
    "xtpParamFind": ["paramFind", "FrameView.paramFind"],
    "xtpParams": ["FrameView.params"],
    "xtpParamNext": ["ParamIterator.next"],
}
READER = {
    "xtpReaderConfigInit": ["Reader.configInit"],
    "xtpReaderCreate": ["Reader.open"],
    "xtpReaderDestroy": ["Reader.close"],
    "xtpReaderInput": ["Reader.input", "Reader.inputRange"],
    "xtpReaderResume": ["Reader.resume"],
    "xtpReaderEnd": ["Reader.finish"],
    "xtpReaderReset": ["Reader.reset"],
    "xtpReaderDrive": ["Reader.drive"],
    "xtpReaderInfo": ["Reader.info", "ReaderView.info"],
}
MAPPING = {**CODEC, **READER}
INLINE = {"xtpDeliveryConfigInit": "configInit", "xtpAccept": "accept", "xtpBusy": "busy",
          "xtpPause": "pause", "xtpReject": "reject", "xtpCommandIsName": "FrameView.commandIsName"}
SCOPED = {
    "FrameView.info": "xl6XtpFrameInfo",
    "FrameView.paramAt": "xl6XtpViewAt",
    "FrameView.paramFind": "xl6XtpViewFind",
    "FrameView.params": "xl6XtpParams",
    "FrameView.commandIsName": "xl6XtpCommandIsName",
    "ParamIterator.next": "xl6XtpParamNext",
    "FrameView.slice": "xl6XtpFrameSlice",
    "Reader.open": "xl6XtpReaderCreate",
    "Reader.configInit": "xl6XtpReaderConfigInit",
    "Reader.close": "xl6ForeignViewCloseV1",
    "Reader.input": "xl6XtpReaderInput",
    "Reader.inputRange": "xl6XtpReaderRange",
    "Reader.lastProgress": "xl6XtpReaderProgress",
    "Reader.resume": "xl6XtpReaderResume",
    "Reader.finish": "xl6XtpReaderEnd",
    "Reader.reset": "xl6XtpReaderReset",
    "Reader.drive": "xl6XtpReaderDrive",
    "Reader.info": "xl6XtpReaderInfo",
    "ReaderView.info": "xl6XtpReaderViewInfo",
}
TRANSPORT = {"xtpTcpWrite", "xtpTlsWrite", "xtpTlsPolicyInit", "xtpWsBegin", "xtpWsData",
             "xtpWsEnd", "xtpWsWrite", "xtpXrudpWrite"}


def language_mapping(table, source):
    if source.splitlines()[:2] != ["import xws", "import xrudp"]:
        raise ValueError("missing XTP peer imports")
    constants, methods = {}, {}
    signed = {"xtpresult", "xtpstatus", "xtpparamresult"}
    for native, owner in (("const xtpframeview*", "FrameView"), ("XL6XtpIterator*", "ParamIterator")):
        declaration = f'export extern "{native}" class {owner} @header("xlang_xtp_codec.h") @lifetime("callback")'
        if source.splitlines().count(declaration) != 1:
            raise ValueError(f"expected one callback-scoped {owner}")
    required = [
        'export extern "XL6XtpReader*" class Reader @header("xlang_xtp_reader.h") '
        '@lifetime("owned") @policy("xl6XtpReaderPolicy")',
        'export extern "xtpreader*" class ReaderView @header("xlang_xtp_reader.h") @lifetime("callback")',
        'export typedef ReaderFrame = func(ReaderView,FrameView) as c_uint',
        'export typedef ReaderDrop = func(ReaderView,c_int)',
    ]
    if any(source.splitlines().count(line) != 1 for line in required):
        raise ValueError("invalid reader lifetime or handler type")
    owner_class = None
    for row in source.splitlines():
        line = row.strip()
        if line.startswith("export const "):
            match = re.fullmatch(r"export const (c_int|c_uint) (XTP_\w+) = (-?\d+)", line)
            if not match:
                raise ValueError(f"invalid XTP constant {line}")
            kind, key, value = match.groups()
            owner = table["enumerators"][key][0]["owner"] if key in table["enumerators"] else None
            if key in constants or kind != ("c_int" if owner in signed else "c_uint"):
                raise ValueError(f"invalid XTP constant type or duplicate {line}")
            constants[key] = int(value)
        owner = re.match(r'export (?:extern "[^"]+" )?class (\w+)', line)
        if owner:
            owner_class = owner[1]
        elif line == "end":
            owner_class = None
        if line.startswith(("static extern ", "extern ")):
            if owner_class is None:
                if line != ('extern "xl6XtpReaderRollback" @header("xlang_xtp_reader.h") @no_raise '
                            '@nonblocking @c_result("local_drop") func _dropReader(Reader reader)'):
                    raise ValueError(f"unexpected XTP helper {line}")
                methods.setdefault((None, "_dropReader", "xl6XtpReaderRollback"), []).append(line)
                continue
            prefix = (r'static extern "(\w+)" @header\("xlang_xtp_codec\.h"\)'
                      if line.startswith("static ") and owner_class != "Reader" else
                      r'static extern "(\w+)"' if line.startswith("static ") else r'extern "(\w+)"')
            match = re.fullmatch(prefix + r' @no_raise .*?func (\w+)\(.*', line)
            if not match:
                raise ValueError(f"invalid XTP method {line}")
            symbol, name = match.groups()
            methods.setdefault((owner_class, name, symbol), []).append(line)
    if constants.keys() != table["macros"].keys() | table["enumerators"].keys():
        raise ValueError("unexpected XTP constants")

    def take(member, entry, count=1):
        if member in SCOPED:
            entry = SCOPED[member]
            owner, name = member.split(".")
        else:
            owner, name = ("Delivery" if entry in INLINE else "Codec"), member
        lines = methods.pop((owner, name, entry), [])
        if len(lines) != count:
            raise ValueError(f"unexpected XTP overloads for {member}")
        if member in ("visit", "FrameView.params"):
            slot = 2 if member == "visit" else 0
            tag = f'@c_sync_callback({slot},-1,0,"last","xlang_xtp_codec.h")'
            if any(tag not in row for row in lines):
                raise ValueError(f"missing synchronous visitor for {member}")
        if count == 2:
            inputs = {kind for row in lines for kind in re.findall(r"\b(bytes|Buffer) input", row)}
            if inputs != {"bytes", "Buffer"}:
                raise ValueError(f"wrong XTP input pair for {member}")
        return lines

    if len(methods.pop((None, "_dropReader", "xl6XtpReaderRollback"), [])) != 1:
        raise ValueError("missing or duplicate reader rollback")
    mapping = {}
    for symbol, names in MAPPING.items():
        signatures = []
        for name in names:
            entry = symbol if symbol == "xtpCodecConfigInit" else "xl6Xtp" + name[0].upper() + name[1:]
            dual = name in ("decode", "paramAt", "paramFind", "visit", "Reader.input", "Reader.inputRange")
            signatures.extend(take(name, entry, 2 if dual else 1))
        mapping[symbol] = dict(c=single(table["functions"][symbol]), language=signatures)
    reader_create = mapping["xtpReaderCreate"]["language"][0]
    for tag in ('@c_ref(0)', '@c_pack(1,"XL6XtpReaderEvents",1,2)', '@c_pack_callback_group(1,"Data",2)',
                '@c_pack_field(1,"Frame",1,"owned_callback")', '@c_pack_field(1,"Drop",2,"owned_callback")',
                '@c_owned_callback(1,-1,"XL6XtpReaderOwner",0)', '@c_owned_callback(2,-1,"XL6XtpReaderOwner",0)',
                '@c_result("owned_view")', '@factory(3,0,_dropReader)',
                'func open(ReaderConfig config, ReaderFrame frame, ReaderDrop? drop=null) as Reader'):
        if reader_create.count(tag) != 1:
            raise ValueError(f"invalid XTP reader factory {tag}")
    for line in mapping["xtpReaderInput"]["language"]:
        index = 7 if "func inputRange(" in line else 5
        if (f"@c_outputs(-1,{index})" not in line or '@c_span(0,"const void*","size_t")' not in line
                or not line.endswith("as (c_int,ReadProgress)")):
            raise ValueError("invalid XTP reader progress")
    for member, contract in (("Reader.lastProgress", "@c_output(1)"), ("FrameView.slice", '@c_output_view(2,"bytes")')):
        if contract not in take(member, None)[0]:
            raise ValueError(f"invalid XTP helper {member}")
    for symbol, name in INLINE.items():
        mapping[symbol] = dict(c=single(table["inline"][symbol]), language=take(name, symbol))
    for kind, helper in (("bytes", "xl6XtpSlice"), ("Buffer", "xl6XtpBufferSlice")):
        if f"func slice({kind} input, Span part)" not in take("slice", helper)[0]:
            raise ValueError(f"wrong XTP slice input for {kind}")
    if methods:
        raise ValueError("unexpected XTP methods")
    return mapping, constants


def probe(table, constants):
    code = declaration_probe(table, constants, include='#include "xlang_xtp.h"', api="XTP_API")
    for name, entries in table["inline"].items():
        signature = single(entries).removeprefix("static inline ")
        if signature.count(name + "(") != 1:
            raise ValueError(f"unexpected inline declaration {name}")
        code += "extern " + signature.replace(name + "(", "expected_" + name + "(") + ";\n"
        code += f"TYPE(__typeof__(&{name}), __typeof__(&expected_{name}));\n"
    for key, (record,) in table["records"].items():
        if record["kind"] == "enum":
            expected = "int" if key in {"xtpresult", "xtpstatus", "xtpparamresult"} else "unsigned int"
            code += f"TYPE({key}, {expected});\n"
    return code + "TYPE(int32_t, int);\nTYPE(uint32_t, unsigned int);\n"

def negative_tests(flags, out, env, source):
    changes = {
        "output": ("xtpframeview* Frame);", "xtpframeview** Frame);"),
        "callback": ("xtpresult (*expected_xtpwriteproc)", "void (*expected_xtpwriteproc)"),
        "token": ("uint64_t _Opaque[4];", "uint64_t _Opaque[3];"),
        "union": ("union { uint32_t ID;", "union { int32_t ID;"),
        "result": ("expected_XTP_E_ARGUMENT=-1,", "expected_XTP_E_ARGUMENT=-2,"),
        "inline": ("expected_xtpReject(int32_t status)", "expected_xtpReject(uint32_t status)"),
    }
    results = {}
    for name, (before, after) in changes.items():
        if before not in source:
            raise ValueError(f"review {name} negative probe")
        path, log = out / (name + ".c"), out / (name + ".log")
        write_text(path, source.replace(before, after, 1))
        proc = subprocess.run([*flags, "-fsyntax-only", path], cwd=out, env=env, capture_output=True, timeout=90)
        log.write_bytes(proc.stdout + proc.stderr)
        if not proc.returncode or b"static assertion failed" not in proc.stderr:
            raise ValueError(f"missing static assertion for {name}")
        results[name] = dict(sourceSha256=sha256(path), diagnosticSha256=sha256(log))
    return results


def check_object(obj, out, env, exports, peer_symbols, host):
    names = run(["nm", "-g", obj], out, env)
    defined = set(re.findall(r"^\w+\s+T\s+(\w+)$", names, re.M))
    internal = {s for s in defined if s.startswith("xtp__")}
    imports = set(re.findall(r"^\s*U\s+(?:__imp_)?(\w+)$", names, re.M))
    api = {s for s in imports if s.startswith(("xrt", "xtp"))}
    if (defined - internal != exports or not peer_symbols <= api or peer_symbols & host
            or api - peer_symbols - host or len(internal) != (2 if len(exports) == 8 else 12)):
        raise ValueError(f"unexpected XTP object surface for {obj.name}")
    return dict(exports=sorted(exports), internal=sorted(internal), resident=sorted(api - peer_symbols),
                peers=sorted(peer_symbols), other=sorted(imports - api), sha256=sha256(obj))


def audit(xrt, sdk, out):
    out.mkdir(parents=True)
    lock = json.loads(BASELINE.read_bytes())
    ref = lock["revision"]
    index = json.loads(DEFAULT_OUT.read_bytes())
    products = lock["products"]
    desc = products["xtp"]["declarationHeader"]
    paths = ["single/xrt.h", desc["path"], "extlibs/xtp/include/xtp/features.h", "LICENSE"]
    paths.extend(products[p]["implementationHeader"]["path"] for p in PEERS)
    paths.extend(item["path"] for item in products["xtp"]["licenses"])
    blobs = read_blobs(xrt, ref, paths)
    inputs = {k: hashlib.sha256(v).hexdigest() for k, v in blobs.items()}
    for item in [desc, lock["rootLicense"], *products["xtp"]["licenses"]]:
        if inputs[item["path"]] != item["sha256"]:
            raise ValueError("stale XTP declaration or license")
    table = dict(product="xtp", revision=ref, header=desc, **inventory(blobs[desc["path"]].decode("utf8")))
    inv = out / "inventory.json"
    inv.write_bytes(render(table))
    if index["revision"] != ref or sha256(inv) != index["products"]["xtp"]["inventorySha256"]:
        raise ValueError("stale XTP declaration inventory")
    headers, deps = {}, []
    for name in PEERS:
        pkg = BINDINGS / name
        data = json.loads((pkg / "xlang.package.json").read_bytes())
        path = f"vendor/{name}.h"
        spec = products[name]["implementationHeader"]
        if sha256(pkg / path) != spec["sha256"] or inputs[spec["path"]] != spec["sha256"]:
            raise ValueError(f"wrong {name} implementation")
        if name != "xtp":
            deps.append({k: data[k] for k in ("name", "version", "abiVersion")})
            paths = [path, "vendor/LICENSE", f"include/xlang_{name}.h"]
            headers[name] = dict(modules=data["artifact"]["xrtModules"], files={p: sha256(pkg / p) for p in paths})
    if (data["name"] != "xtp" or data["version"] != "3.0.0" or data["abiVersion"] != "1"
            or data["dependencies"] != deps or sha256(PACKAGE / "vendor/LICENSE") != inputs["LICENSE"]):
        raise ValueError("unexpected XTP package metadata")
    features = blobs["extlibs/xtp/include/xtp/features.h"].decode("utf8")
    modules = re.findall(r"^#define (XRT_MODULE_\w+)", features, re.M)
    if data["artifact"]["xrtModules"] != modules:
        raise ValueError("stale XTP Core modules")
    source = PACKAGE / "src/codec.xl"
    reader = PACKAGE / "src/reader.xl"
    if (data["artifact"]["xlSources"] != ["src/codec.xl", "src/reader.xl"]
            or data["artifact"]["cSources"] != ["native/xtp.c", "native/codec.c", "native/reader.c"]):
        raise ValueError("unexpected XTP source set")
    mapping, constants = language_mapping(table, source.read_text(encoding="utf8") + "\n" +
                                          reader.read_text(encoding="utf8"))
    abi = out / "abi.c"
    code = probe(table, constants)
    write_text(abi, code)
    env = dict(os.environ, LC_ALL="C")
    flags = ["gcc", "-std=gnu11", "-O2", "-Wall", "-Wextra", "-Werror"]
    selected = sorted(set(modules).union(*(v["modules"] for v in headers.values())))
    full = [*flags, *("-D" + m for m in selected)]
    for name in PEERS:
        full.extend(["-I", BINDINGS / name / "include"])
    host = ROOT / "src/runtime/xl6_host_xrt_symbols.h"
    catalog = set(re.findall(r"^XL6_HOST_XRT_SYMBOL\((\w+)\)$", host.read_text(encoding="utf8"), re.M))
    exports = set(table["functions"])
    sets = {"full": exports, "core": exports - TRANSPORT, "codec": set(CODEC)}
    if [len(e) for e in sets.values()] != [42, 34, 8]:
        raise ValueError("unexpected XTP public declarations")
    upstream = out / "upstream"
    upstream.mkdir()
    (upstream / "xrt.h").write_bytes(blobs["single/xrt.h"])
    for mode, module in (("core", "XTP"), ("codec", "XTP_CODEC")):
        write_text(out / (mode + ".c"), f'#include <xrt.h>\n#define XTP_MODULE_{module}\n'
                   '#define XTP_IMPLEMENTATION\n#include "xtp.h"\n')
    objects = {}
    for target, include in (("upstream", upstream), ("sdk", sdk)):
        common = [*full, "-I", include]
        run([*common, "-fsyntax-only", abi], out, env)
        if target == "sdk":
            negative = negative_tests(common, out, env, code)
        for mode, public in sets.items():
            obj = out / f"{target}-{mode}.o"
            if mode == "full":
                command = [*common, "-c", PACKAGE / "native/xtp.c"]
                peers = set().union(*LINK.values())
            else:
                command = [*flags, "-DXRT_MODULE_RANDOM_SECURE", "-I", include, "-I", PACKAGE / "vendor",
                           "-c", out / (mode + ".c")]
                peers = set()
            run([*command, "-o", obj], out, env)
            proof = check_object(obj, out, env, public, peers, catalog)
            if len(proof["resident"]) != {"full": 11, "core": 3, "codec": 0}[mode]:
                raise ValueError(f"unexpected {mode} host imports")
            if target == "sdk":
                for field in ("resident", "internal", "peers", "exports"):
                    if proof[field] != objects["upstream-" + mode][field]:
                        raise ValueError(f"the SDK changed {mode} {field}")
            objects[target + "-" + mode] = proof
    fields = {k: [] if row["kind"] == "enum" else [p for p, _ in field_layout(row["fieldDeclarations"])]
              for k, (row,) in table["records"].items()}
    report = dict(revision=ref, inputs=inputs, inventorySha256=sha256(inv), headers=headers,
                  implementationSha256=sha256(PACKAGE / "vendor/xtp.h"), sdkSha256=sha256(sdk / "xrt.h"),
                  linkDependencies=LINK, objects=objects, codec=objects["sdk-full"], codecFields=fields,
                  probeSha256=sha256(abi), negative=negative, constants=constants, mapping=mapping,
                  unmapped=sorted(exports - MAPPING.keys()), sourceSha256=sha256(source),
                  readerSourceSha256=sha256(reader))
    write_text(out / "report.json", json.dumps(report, indent=2, sort_keys=True) + "\n")
    return report


def check_installed(root):
    for name in PEERS:
        pkg, original = root / name, BINDINGS / name
        artifacts(pkg)
        for path in (f"vendor/{name}.h", "vendor/LICENSE"):
            if sha256(pkg / path) != sha256(original / path):
                raise ValueError(f"wrong {name} input {path}")
    for adapter in ("native/codec.c", "native/reader.c"):
        if sha256(PACKAGE / adapter) != sha256(root / "xtp" / adapter):
            raise ValueError(f"stale xtp adapter {adapter}")
    for folder in ("examples", "include", "src"):
        for path in (PACKAGE / folder).glob("*"):
            if path.is_file() and sha256(path) != sha256(root / "xtp" / folder / path.name):
                raise ValueError(f"stale xtp file {path}")


def check(xl, out, source):
    if not source:
        check_installed(xl.parent / "extlibs")
    if {f.stem for f in (PACKAGE / "examples").glob("*.xl")} != EXAMPLES.keys():
        raise ValueError("missing xtp example or expectation")
    verify(xl, out, source, 420, source_root=PACKAGE, peers=PEERS, contracts=CONTRACTS,
           examples=EXAMPLES, native_controls=CONTROLS)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", required=True, type=Path)
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("--source", action="store_true")
    args = parser.parse_args()
    check(args.xl.resolve(), args.out.resolve(), args.source)
