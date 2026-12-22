"""Stage xtp alongside XWS and XRUDP."""

from check_xtp import DEPENDENCIES, audit
from stage_xrt_native import build as build_provider, run_cli


def build(package, sdk, host_include, repository, out, *, dependencies, gcov=False):
    return build_provider(package, sdk, host_include, repository, out, gcov=gcov, product="xtp", audit=audit,
                          core_records={"xstrview": ["Data", "Size"], "xbytesview": ["Data", "Size"]}, dependencies=dependencies)


if __name__ == "__main__":
    run_cli(__doc__, "xtp", build, header_dependencies=DEPENDENCIES)
