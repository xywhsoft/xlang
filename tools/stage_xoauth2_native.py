"""Audit XOAUTH2 declarations and build paired static and hosted providers."""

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


PACKAGE = ROOT / "lib/bindings/xoauth2"
INTERNAL = set("""
xoauth2__base64url xoauth2__build_auth_header xoauth2__build_refresh_request
xoauth2__build_token_request xoauth2__client_clear_owned xoauth2__error xoauth2__future_wait
xoauth2__parse_token_response xoauth2__url_parse xoauth2__url_safe xoauth2__url_tls_names
""".split())
IMPORTS = sorted("""
xrtAtomic32CompareExchange xrtAtomic32Store xrtBase64EncodeNew xrtBufferAppend xrtBufferInit
xrtBufferRemove xrtBufferResize xrtBufferUnit xrtBufferView xrtClearError xrtConstTimeEqual
xrtErrorBuild xrtErrorCode xrtErrorDomain xrtErrorFree xrtErrorKind xrtErrorRef xrtErrorWrap xrtFree
xrtFutureCancel xrtFutureDestroy xrtFutureError xrtFutureState xrtFutureValue xrtFutureWaitFor
xrtGetError xrtHttp1BodyInit xrtHttp1BodyLimitsInit xrtHttp1BodyRead xrtHttp1LimitsInit
xrtHttp1RequestWrite xrtHttp1ResponseBodyPlan xrtHttp1ResponseParse xrtJsonParse xrtMalloc
xrtNetAddrParse xrtNetBytesView xrtNetDialAsync xrtNetDialConfigInit xrtNetEngineConfigInit
xrtNetEngineCreate xrtNetEngineStart xrtNetEngineTryDestroy xrtNetResolverCreate
xrtNetResolverDestroy xrtNetStreamAbort xrtNetStreamClose xrtNetStreamDestroy xrtNetStreamError
xrtNetStreamRecvAsync xrtNetStreamRef xrtNetStreamSend xrtNetStreamStats xrtNetStreamWaitAsync
xrtNow xrtSecureRandom xrtSecureZero xrtSetError xrtSetErrorInfo xrtSetErrorTake xrtSha256 xrtSleep
xrtStrView xrtStrViewN xrtThreadYield xrtTimeUnix xrtTimer xrtTlsClientConfigInit xrtTlsDialAsync
xrtTlsDialConfigInit xrtTlsStreamAbort xrtTlsStreamClose xrtTlsStreamDestroy xrtTlsStreamRecvAsync
xrtTlsStreamRef xrtTlsStreamSendAsync xrtTlsStreamWaitAsync xrtTlsVerifierConfigInit
xrtTlsVerifierCreate xrtTlsVerifierRelease xrtValueGetInt xrtValueGetString xrtValueIs
xrtValueObjectGet xrtValueObjectHas xrtValueRelease xrtX509StoreAddPem xrtX509StoreCreate
xrtX509StoreFree xrtX509StoreSystem
""".split())
CORE = {"xstrview": ["Data", "Size"]}


METHODS = {
    "ConfigInit": "configInit", "PkceGenerate": "pkceGenerate", "StateGenerate": "stateGenerate",
    "UrlEncode": "urlEncode", "LastError": "lastError", "UseGithub": "Client.useGithub",
    "UseGoogle": "Client.useGoogle", "UseWechat": "Client.useWechat", "UseMicrosoft": "Client.useMicrosoft",
    "UseCustom": "Client.useCustom", "ClientUnit": "Client.unit", "BeginLogin": "Client.beginLogin",
    "CompleteLogin": "Client.completeLogin", "Refresh": "Client.refresh", "NonceConsume": "Client.nonceConsume",
    "GetUserInfo": "Client.getUserInfo", "GetWechatUserInfo": "Client.getWechatUserInfo",
    "HttpGet": "Client.httpGet", "TokenExpiring": "Token.expiring", "TokenFree": "Token.close",
    "HttpXrtCreate": "HttpTransport.open", "HttpXrtCleanup": "HttpTransport.cleanup",
    "HttpXrtDestroy": "HttpTransport.release", "HttpXrt": "HttpTransport.request",
    "HttpXrtCleanupPending": "cleanupPending", "HttpXrtInit": "HttpTransport.init",
    "HttpXrtUnit": "HttpTransport.unit",
}


def check_transport(methods, adapter):
    """Check the visible lifecycle, argument slots and native ownership transitions."""
    def need(method, expected):
        rows = methods[method]
        if not all(any(token in row for row in rows) for token in expected):
            raise ValueError(f"incorrect XOAUTH2 transport declaration for {method}")

    for method, symbol in (("open", "Create"), ("init", "Init")):
        rows = methods["HttpTransport." + method]
        for engine, ca, signature in (
            (False, False, '@c_null(1,"const char*")'),
            (False, True, '@c_cstr(0)'),
            (True, False, '@c_null(2,"const char*")'),
            (True, True, '@c_cstr(1)'),
        ):
            name = symbol + ("On" if engine else "") + ("WithCa" if ca else "")
            args = ("NetEngine engine, " if engine else "") + ("string caPem, " if ca else "") + "int64 timeoutMs=0"
            decl = (f'extern "xl6Xoauth2Transport{name}" @no_raise {signature} '
                    f'@c_result("bool_status") func {method}({args})')
            if rows.count(decl) != 1:
                raise ValueError(f"incorrect XOAUTH2 transport overload {method}({args})")
    need("HttpTransport.request", [
        '"xl6Xoauth2TransportRequest"', '@c_pack(1,"XL6Xoauth2Request",0,4)',
        *(f'@c_pack_field(1,"{key}",{index},"c_string")'
          for index, key in enumerate(("method", "url", "body", "authorization"))),
        '@c_output_bytes(2,3,"char*","size_t","xrt",0,4)',
        'request(string method, string url, string? body=null, string? authorization=null) as (bytes,c_int)',
    ])
    need("newTransport", ['"xl6Xoauth2NewTransport"', '@factory(0,0,rollbackTransport)'])
    need("cleanupPending", ['"xl6Xoauth2TransportPending"', '@c_outputs(1,2)',
                            'cleanupPending(int64 timeoutMs=0) as (bool,c_size)'])
    need("HttpTransport.close", ['"xl6ForeignViewCloseV1"', '@c_control(0)'])
    for method, symbol in (("cleanup", "Cleanup"), ("unit", "Unit"), ("release", "Destroy")):
        need("HttpTransport." + method, [f'"xl6Xoauth2Transport{symbol}"', f'func {method}()'])

    source = re.sub(r"/\*.*?\*/|//[^\n]*", "", adapter, flags=re.S)

    def ordered(function, *parts):
        match = re.search(rf"\b{function}\([^;{{]*\)\s*\{{(.*?)\n\}}", source, re.S)
        if not match:
            raise ValueError(f"missing XOAUTH2 transport adapter {function}")
        body = " ".join(match[1].split())
        for token in parts:
            pos = body.find(token)
            if pos < 0:
                raise ValueError(f"incorrect XOAUTH2 transport call in {function}: {token}")
            body = body[pos + len(token):]

    for hook in (".CallBegin = beginClientCall", ".CallEnd = endClientCall", ".TraceRaw = traceClient",
                 ".flags = XL6_FOREIGN_VIEW_DEFER_ACTIVE_DESTROY", ".TraceRaw = traceTransport"):
        if source.count(hook) != 1:
            raise ValueError(f"missing XOAUTH2 ownership hook {hook}")
    ordered("xl6Xoauth2TransportPending", "xoauth2HttpXrtCleanupPending(timeoutMs, pending)")
    ordered("traceTransport", "!self->borrowed", "visit(xrtNetEngineOwnership(self->borrowed), context)")
    ordered("pinEngine", "xrtNetEngineCurrent(engine)", "xrtNetEnginePin(engine)", "self->borrowed = engine")
    ordered("releaseEngine", "xrtNetEngineUnpin(self->borrowed)", "self->borrowed = NULL")
    ordered("configureTransport", "self->active || self->cleanupOnly", "xl6ForeignNetClientVisitV1",
            "xoauth2HttpXrtCreate(self->borrowed, caPem, timeoutMs)",
            "xoauth2HttpXrtInit(self->http, self->borrowed, caPem, timeoutMs)",
            "self->cleanupOnly = !self->active", "releaseEngine(self)")
    ordered("xl6Xoauth2TransportUnit", "self->active = false", "self->cleanupOnly = true",
            "xoauth2HttpXrtUnit(self->http)")
    ordered("xl6Xoauth2TransportCleanup", "self->active = false", "self->cleanupOnly = true",
            "!xoauth2HttpXrtCleanup(self->http)", "releaseEngine(self)", "self->cleanupOnly = false")
    ordered("xl6Xoauth2TransportDestroy", "!xl6Xoauth2TransportCleanup(self)", "xoauth2HttpXrtDestroy(self->http)",
            "self->http = NULL")
    ordered("dropTransport", "!xl6Xoauth2TransportDestroy(raw)", "xrtFree(raw)")
    ordered("xl6Xoauth2TransportRequest", "!self->active", "xrtNetEngineCurrent(self->borrowed)",
            "xoauth2HttpXrt(request->method, request->url, request->body, request->authorization, body, status, self->http)",
            "strlen(*body)")

    need("Client.useHttp", ['"xl6Xoauth2UseHttp"', '@c_owned_callback(0,-1,"XL6Xoauth2HttpOwner",0)',
                            '@c_result("bool_status") func useHttp(HttpHandler callback)'])
    need("Client.stopHttp", ['"xl6Xoauth2StopHttp"', '@c_result("bool_status") func stopHttp()'])
    need("HttpRequest.reply", ['"xl6Xoauth2Reply"', '@c_text_view(1)', 'func reply(c_int status, string body) as bool'])
    ordered("traceClient", "visit(owner->callback.reference, context)")
    ordered("beginClientCall", "owner->inCallback", "xrtSetErrorKind(XERR_STATE)", "return false")
    ordered("xl6Xoauth2UseHttp", "callback->Hold(callback->reference.Data)",
            "!xl6Xoauth2DetachHttp(client)", "callback->Drop(callback->reference.Data)",
            "clearHandler(owner)", "owner->callback = *callback", "owner->handler = handler",
            "client->Config.Http = invokeHttp", "client->Config.HttpContext = owner")
    ordered("clearHandler", "owner->client.Config.Http = NULL", "owner->handler = NULL",
            "saved.Drop(saved.reference.Data)")
    ordered("xl6Xoauth2Reply", "request->response || status < 100 || status > 599", "memchr(body.Data, 0, body.Size)",
            "xrtMalloc(body.Size + 1)", "memcpy(response, body.Data, body.Size)", "response[body.Size] = 0")
    ordered("invokeHttp", "xl6ErrorScopeBegin(&scope)", "owner->inCallback = true",
            "owner->handler(&request, owner->data)", "owner->inCallback = false", "xl6ErrorScopeEnd(&scope)",
            "!result.ok || !request.response", "xrtFree(request.response)", "xrtSetErrorTake(result.error)",
            "*response = request.response", "*status = request.status")


def api_mapping(table):
    methods = {}
    for filename in ("xoauth2.xl", "client.xl", "transport.xl"):
        language = (PACKAGE / "src" / filename).read_text(encoding="utf8")
        owner = ""
        for line in re.sub(r"([,(])\n +", r"\1", language).splitlines():
            if line.startswith("export extern ") and " class " in line:
                owner = line.split(" class ")[1].split()[0] + "."
            if line == "end":
                owner = ""
            if (line.startswith("export extern ") or line.startswith("    extern ")) and " func " in line:
                key = owner + line.split(" func ")[1].split("(")[0]
                methods.setdefault(key, []).append(line.strip())
    helpers = {"createClient", "Client.close", "Client.useDirectHttp", "Client.stopDirectHttp",
               "Client.useHttp", "Client.stopHttp", "HttpRequest.reply", "newTransport", "HttpTransport.close"}
    counts = {"createClient": 2, "Client.httpGet": 2, "Client.useDirectHttp": 2,
              "HttpTransport.open": 4, "HttpTransport.init": 4}
    if (methods.keys() != set(METHODS.values()) | helpers
            or any(len(rows) != counts.get(key, 1) for key, rows in methods.items())):
        raise ValueError("unexpected XOAUTH2 language methods")
    transport = (PACKAGE / "native/transport.c").read_text(encoding="utf8")
    adapter = (PACKAGE / "native/client.c").read_text(encoding="utf8") + transport
    check_transport(methods, adapter)
    client = (PACKAGE / "src/client.xl").read_text(encoding="utf8")
    required = ['@policy("xl6Xoauth2ClientPolicy") @scope("XL6Xoauth2ClientScope")',
                'class HttpRequest @header("xlang_xoauth2_client.h") @lifetime("callback")',
                'export typedef HttpHandler = func(HttpRequest)']
    for name in ("method", "url", "body", "authorization"):
        result = "string?" if name in ("body", "authorization") else "string"
        required.append(f'extern "{name}" @c_field @c_result("cstring") get {name}() as {result}\n')
    if any(client.count(item) != 1 for item in required):
        raise ValueError("unexpected XOAUTH2 request lifetime or field mapping")
    if table["functions"].keys() != {"xoauth2" + name for name in METHODS}:
        raise ValueError("incomplete XOAUTH2 entry mapping")
    result = {}
    for name, rows in table["functions"].items():
        entry = METHODS[name.removeprefix("xoauth2")]
        declarations = methods[entry]
        if name not in adapter and not any(f'"{name}"' in row for row in declarations):
            raise ValueError(f"no XOAUTH2 binding for {name}")
        result[name] = dict(declaration=single(rows), method=entry, language=declarations, scope="method")
    return result, {key: methods[key] for key in sorted(helpers)}


def mapped_constants(table):
    language = (PACKAGE / "src/xoauth2.xl").read_text(encoding="utf8")
    names = re.findall(r"^export const c_int (XOAUTH2_\w+) = (-?\d+)$", language, re.M)
    constants = {name: int(value) for name, value in names}
    if (len(names) != 14 or len(constants) != 14
            or constants.keys() != table["macros"].keys() | table["enumerators"].keys()):
        raise ValueError("unexpected XOAUTH2 constants")
    return constants


def reject_changes(code, flags, env, out):
    changes = {
        "signature": ("bool expected_xoauth2StateGenerate", "int expected_xoauth2StateGenerate"),
        "callback": ("bool (*expected_xoauth2httpproc)", "void (*expected_xoauth2httpproc)"),
        "storage": ("char sState[128]", "char sState[64]"),
        "expiry": ("int64_t ExpiresIn;", "uint64_t ExpiresIn;"),
        "status": ("expected_XOAUTH2_ERROR_ARGUMENT       = 1", "expected_XOAUTH2_ERROR_ARGUMENT       = 2"),
        "macro": ("SAME((long long)XOAUTH2_VERSION_MAJOR, 2);", "SAME((long long)XOAUTH2_VERSION_MAJOR, 3);"),
    }
    result = {}
    for key, (original, modified) in changes.items():
        if original not in code:
            raise ValueError(f"missing XOAUTH2 control {key}")
        path = out / (key + ".c")
        path.write_bytes(code.replace(original, modified, 1).encode())
        proc = subprocess.run([*flags, "-fsyntax-only", path], cwd=out, env=env, capture_output=True, timeout=120)
        (out / (key + ".log")).write_bytes(proc.stderr)
        if not proc.returncode or b"static assertion failed" not in proc.stderr:
            raise ValueError(f"wrong failure for XOAUTH2 control {key}")
        result[key] = dict(input=sha256(path), diagnostic=hashlib.sha256(proc.stderr).hexdigest())
    return result


def audit(xrt, sdk, out):
    out.mkdir(parents=True)
    baseline = json.loads(BASELINE.read_bytes())
    ref = baseline["revision"]
    spec = baseline["products"]["xoauth2"]
    decl, impl = spec["declarationHeader"], spec["implementationHeader"]
    items = [decl, impl, baseline["rootLicense"], *spec["licenses"]]
    blobs = read_blobs(xrt, ref, sorted({"single/xrt.h", *(v["path"] for v in items)}))
    for item in items:
        if hashlib.sha256(blobs[item["path"]]).hexdigest() != item["sha256"]:
            raise ValueError(f"stale XOAUTH2 input {item['path']}")
    if sha256(PACKAGE / "vendor/xoauth2.h") != impl["sha256"]:
        raise ValueError("stale XOAUTH2 implementation")
    manifest = json.loads((PACKAGE / "xlang.package.json").read_bytes())
    if (manifest["version"], manifest["abiVersion"], manifest["dependencies"]) != ("2.0.0", "1", []):
        raise ValueError("unexpected XOAUTH2 package identity")
    table = dict(product="xoauth2", revision=ref, header=decl, **inventory(blobs[decl["path"]].decode()))
    path = out / "inventory.json"
    path.write_bytes(render(table))
    index = json.loads(DEFAULT_OUT.read_bytes())
    if index["revision"] != ref or sha256(path) != index["products"]["xoauth2"]["inventorySha256"]:
        raise ValueError("stale XOAUTH2 inventory")
    exports = sorted(table["functions"])
    if len(exports) != 27 or sorted(table["callbacks"]) != ["xoauth2httpproc"]:
        raise ValueError("unexpected XOAUTH2 API")
    if manifest["artifact"].get("runtimeSymbols") != ["xl6ForeignNetClientVisitV1", "xl6ErrorScopeBegin", "xl6ErrorScopeEnd"]:
        raise ValueError("unexpected XOAUTH2 runtime imports")
    api, helpers = api_mapping(table)
    constants = mapped_constants(table)
    modules = manifest["artifact"]["xrtModules"]
    required = re.findall(rb"^#define (XRT_MODULE_\w+)$", blobs[impl["path"]], re.M)
    if modules != ["XRT_MODULE_CORE", *(m.decode() for m in required)]:
        raise ValueError("unexpected XOAUTH2 modules")
    host = ROOT / "src/runtime/xl6_host_xrt_symbols.h"
    allowed = set(re.findall(r"^XL6_HOST_XRT_SYMBOL\((\w+)\)$", host.read_text(encoding="utf8"), re.M))
    if not set(IMPORTS) <= allowed:
        raise ValueError("the host cannot supply all XOAUTH2 imports")

    code = declaration_probe(table, constants, include='#include "xlang_xoauth2.h"', api="XRT_API")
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
        run([*flags, "-fsyntax-only", abi], out, env)
        if target == "sdk":
            negative = reject_changes(code, flags, env, out)
        obj = out / (target + ".o")
        run([*flags, "-c", PACKAGE / "native/xoauth2.c", "-o", obj], out, env)
        symbols = run(["nm", "-g", obj], out, env)
        defined = set(re.findall(r"^\w+\s+T\s+(\S+)$", symbols, re.M))
        needed = set(re.findall(r"^\s*U\s+(?:__imp_)?(\S+)$", symbols, re.M))
        if defined != set(exports) | INTERNAL or sorted(s for s in needed if s.startswith(("__xrt", "xrt"))) != IMPORTS:
            raise ValueError(f"unexpected {target} XOAUTH2 object surface")
        objects[target] = dict(sha256=sha256(obj), other=sorted(needed - set(IMPORTS)))
    fields = {name: [key for key, _ in field_layout(row["fieldDeclarations"])]
              for name, (row,) in table["records"].items() if row["kind"] != "enum"}
    result = dict(revision=ref, sdkSha256=sha256(sdk / "xrt.h"), upstreamXrtSha256=sha256(upstream / "xrt.h"),
                  implementationSha256=impl["sha256"], inventorySha256=sha256(path), probeSha256=sha256(abi),
                  constants=constants, objects=objects, language=api, helpers=helpers,
                  codecFields=fields, negative=negative,
                  codec=dict(internal=sorted(INTERNAL), exports=exports, resident=IMPORTS,
                             inlineTimer=True, inlineWaitErrors=True, mingwSnprintf=os.name == "nt"))
    (out / "report.json").write_bytes(render(result))
    return result


def build(package, sdk, host_include, repository, out, *, gcov=False):
    return build_provider(package, sdk, host_include, repository, out, gcov=gcov, product="xoauth2", audit=audit, core_records=CORE)


if __name__ == "__main__":
    run_cli(__doc__, "xoauth2", build)
