"""Stage the xllm-session provider with its audited upstream and host ABI."""

from check_xllm_host import session_audit
from stage_xrt_native import build as build_provider, run_cli


def build(package, sdk, host_include, repository, out, *, dependencies, gcov=False):
    return build_provider(package, sdk, host_include, repository, out, gcov=gcov, product="xllm-session",
                          audit=session_audit, core_records={}, dependencies=dependencies)


if __name__ == "__main__":
    run_cli(__doc__, "xllm-session", build, header_dependencies=("xllm",))
