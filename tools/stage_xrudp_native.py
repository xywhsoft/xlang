"""Stage the audited XRT xrudp wire, datagram, recovery, stream, address, cipher, Noise, handshake, session, endpoint and future providers."""

from check_xrudp import audit
from stage_xrt_native import build as build_provider, run_cli


def build(package, sdk, host_include, repository, out, *, gcov=False):
    core = {
        "xnetaddr": ["Family", "Port", "Scope", "Address"],
        "xatomic32": [], "xatomic64": [],
        "xmutex": ["Alignment", "Storage"], "xnetpost": ["Alignment", "Storage"],
        "xnetudpconfig": ["ReceiveSize", "ReceiveConcurrency", "ReceiveBatch", "ReceiveMeta", "ReceiveQueueLimit",
                          "ReceiveQueueByteLimit", "Overflow", "Truncation", "ErrorSize", "ErrorQueueLimit",
                          "ErrorQueueByteLimit", "ErrorOverflow", "SendHighWater", "SendLowWater", "SendLimit",
                          "SendPacketLimit", "SendConcurrency", "ReceiveBuffer", "SendBuffer", "HopLimit", "TrafficClass",
                          "PathMtu", "ReuseAddress", "ReusePort", "ExclusiveAddress", "Broadcast", "IPv6Only", "ReceiveErrors"],
        "xnetudpevents": ["Open", "Receive", "DatagramError", "Error", "HighWater", "LowWater", "Drain", "Close"],
        "xnetudpmessage": ["Remote", "Meta", "Data", "Size", "Flags"],
        "xnetdgramsend": ["Remote", "Data", "Size"],
        "xbytesview": ["Data", "Size"],
        "xsha256": ["State", "Size", "Buffer", "Guard", "BufferSize"],
        "xhmacsha256": ["Inner", "Outer", "Guard"],
    }
    return build_provider(package, sdk, host_include, repository, out, gcov=gcov, product="xrudp", audit=audit, core_records=core)


if __name__ == "__main__":
    run_cli(__doc__, "xrudp", build)
