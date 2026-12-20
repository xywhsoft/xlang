"""Compare installed XSSH wire and packet operations with the same provider called by handwritten C."""

from check_xhttp_server_bench import measure_installed, run_cli
from check_xssh import PACKAGE, check_installed


WORKLOADS = {"wire": ("read", "buffer", "write", "literal", "truncated", "choose", "banner", "inputs", "negative", "init"),
             "reply_queue": ("open", "front", "cycle", "resize", "empty"),
             "channel_core": ("open", "limit", "credit", "reject", "close"),
             "channel_io": ("open", "writable", "receive", "abort", "write", "borrow", "ref"),
             "pty": ("read", "write", "encode", "decode", "reject", "iterate"),
             "requests": ("signal", "write", "bytes", "buffer", "notice", "short"),
             "channels": ("count", "lookup", "resolve", "visit", "iterate", "churn", "observe", "native_counter", "field"),
             "transport": ("tag", "write", "bytes", "buffer", "extensions", "iterate"),
             "kexinit": ("defaults", "write", "bytes", "buffer", "selection", "features"),
             "state": ("init", "rule", "check", "commit", "reject", "close"),
             "rekey": ("policy", "init", "check", "send", "receive", "reset"),
             "transport_core": ("lifetime", "gate", "timer", "state", "inspect", "reject"),
             "hostkey": ("read", "line", "decode", "match", "fingerprint", "verify"),
             "known_hosts": ("line", "patterns", "key", "next", "check", "reject"),
             "kex_exchange": ("lifetime", "ready", "phase", "prepare", "inspect", "reject"),
             "methods": ("name", "prompt", "reply", "signed", "parsekey", "host"),
             "stream": ("state", "attached", "phase", "reader", "copy", "empty"),
             "listener": ("state", "attached", "phase", "reader", "copy", "empty"),
             "client_future": ("ready", "drain", "close", "global"),
             "client_session": ("resize", "break", "request", "reuse"),
             "client_writer": ("exact", "short", "open", "default"),
             "client": ("state", "current", "phase", "channels", "replies", "reserve", "attach_state", "attach_current",
                        "dial_state", "dial_current"),
             "client_core": ("config", "lifetime", "methods", "prepare", "pending", "reject"),
             "identity": ("size", "decode", "read", "encrypted", "publics", "next"),
             "reader": ("lifetime", "state", "phase", "host", "partial", "reject"),
             "session_tcp": ("lifetime", "action", "feed", "copy", "prepare", "reject"),
             "transport_tcp": ("lifetime", "size", "feed", "copy", "prepare", "reject"),
             "session_core": ("lifetime", "action", "phase", "split", "combined", "reject"),
             "connection": ("lifetime", "active", "global", "early", "channels", "abort"),
             "login": ("lifetime", "event", "phase", "early", "requestview", "write"),
             "forward": ("emit", "parseglobal", "result", "open", "parsechannel", "refuse"),
             "auth": ("request", "challenge", "parse", "next", "response", "budget"),
             "kex_session": ("lifetime", "event", "negotiation", "prepare", "complete", "reject"),
             "kex_method": ("read", "write", "measure", "pack", "digest", "derive"),
             "messages": ("read", "range", "write", "request", "reject", "failure", "bytes_range", "buffer"),
             "channel": ("limit", "send", "receive", "close", "reject"),
             "codec": ("open", "measure", "inspect", "read", "commit", "abort"),
             "packet": ("measure", "read", "buffer", "callback", "closure", "short", "reject", "random", "secure", "disabled")}


def measure(xl, out, workload, mode, pairs, warm):
    check_installed(xl.parent / "extlibs/xssh")
    bench = PACKAGE / "bench"
    measure_installed(xl, out, workload, mode, pairs, warm, source=bench / f"{workload}.xl",
                      reference=bench / "reference.c", peers=("xssh",), scenarios=WORKLOADS[workload])


if __name__ == "__main__":
    run_cli(__doc__, WORKLOADS, "wire", measure)
