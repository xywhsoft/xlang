"""Stage the audited XRT xrudp wire, datagram, recovery, stream, address, cipher, Noise, handshake and session providers."""

from check_xrudp import audit
from stage_xrt_native import build as build_provider, run_cli


def build(package, sdk, host_include, repository, out):
    core = {
        "xbytesview": ["Data", "Size"],
        "xsha256": ["State", "Size", "Buffer", "Guard", "BufferSize"],
        "xhmacsha256": ["Inner", "Outer", "Guard"],
    }
    return build_provider(package, sdk, host_include, repository, out, product="xrudp", audit=audit, core_records=core)


if __name__ == "__main__":
    run_cli(__doc__, "xrudp", build)
