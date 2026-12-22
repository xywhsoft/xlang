"""Stage xwork alongside the five matched model and HTTP packages."""

from check_xwork import DEPENDENCIES, audit
from stage_xrt_native import build as build_provider, run_cli


def build(package, sdk, host_include, repository, out, *, dependencies, gcov=False):
    return build_provider(package, sdk, host_include, repository, out, gcov=gcov, product="xwork", audit=audit,
                          core_records={}, dependencies=dependencies)


if __name__ == "__main__":
    run_cli(__doc__, "xwork", build, header_dependencies=DEPENDENCIES)
