"""Stage the xllm provider with its audited upstream and host ABI."""

from check_xllm_host import model_audit
from stage_xrt_native import build as build_provider, run_cli


def build(package, sdk, host_include, repository, out, *, gcov=False):
    return build_provider(package, sdk, host_include, repository, out, gcov=gcov, product="xllm",
                          audit=model_audit, core_records={})


if __name__ == "__main__":
    run_cli(__doc__, "xllm", build)
