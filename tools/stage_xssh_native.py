"""Stage the XRT xssh static archive and dynamically bound provider."""

from check_xssh import audit
from stage_xrt_native import build as build_provider, run_cli


def build(package, sdk, host_include, repository, out, *, gcov=False):
    core = {"xbytesview": ["Data", "Size"], "xstrview": ["Data", "Size"]}
    return build_provider(package, sdk, host_include, repository, out, gcov=gcov, product="xssh", audit=audit, core_records=core)


if __name__ == "__main__":
    run_cli(__doc__, "xssh", build)
