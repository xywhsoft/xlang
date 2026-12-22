"""Stage the audited XRT xrpc duplex, calls, dispatch, codec and pending-call providers."""

from check_xrpc import audit
from stage_xrt_native import build as build_provider, run_cli


def build(package, sdk, host_include, repository, out, *, gcov=False):
    core = {"xstrview": ["Data", "Size"], "xrpcpendingstatus": [], "xrpcpendingresolutionstatus": [],
            "xrpcpendingerror": [], "xrpciderror": [], "xrpccodecerror": [], "xrpcdecodemode": [],
            "xrpcdecodestatus": [], "xrpcinvalidreason": [], "xrpcmessagekind": [], "xrpcvaluekind": [],
            "xrpcresponseerror": [], "xrpcresponsestatus": [], "xrpcreceiveerror": [],
            "xrpcdispatcherror": [], "xrpcmethodserror": [], "xrpcmethodsstatus": [], "xrpccallstatus": [], "xrpcdelivery": [], "xrpccallfinish": [],
            "xrpccallerror": [], "xrpcduplexadmission": [], "xrpcduplexerror": []}
    return build_provider(package, sdk, host_include, repository, out, gcov=gcov, product="xrpc", audit=audit, core_records=core)


if __name__ == "__main__":
    run_cli(__doc__, "xrpc", build)
