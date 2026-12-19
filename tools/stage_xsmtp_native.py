"""Stage the SMTP wire and session provider alongside the matched XMail provider."""

from check_xsmtp import audit
from stage_xrt_native import build as build_provider, run_cli


def build(package, sdk, host_include, repository, out, *, dependencies):
    return build_provider(package, sdk, host_include, repository, out, product="xsmtp", audit=audit,
                          core_records={"xstrview": ["Data", "Size"], "xbytesview": ["Data", "Size"]},
                          dependencies=dependencies)


if __name__ == "__main__":
    run_cli(__doc__, "xsmtp", build, header_dependencies=("xmail",))
