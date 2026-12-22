"""Optional GCC instrumentation of hosted providers for isolated call coverage."""


def add_gcov_option(parser):
    parser.add_argument("--gcov", action="store_true",
                        help="test only: instrument the shared provider with GCC counters")


def compile_flags(enabled, product=None):
    # Worker callbacks may run concurrently in the same process.
    if not enabled:
        return []
    # The profiled MinGW build of XRUDP reports uninitialised state after
    # inlining. Keep its stage boundary intact. Other libraries (notably
    # XWORK) rely on inlining for their audited XRT import set.
    flags = ["--coverage", "-fprofile-update=atomic"]
    if product == "xrudp":
        flags.append("-fno-inline")
    return flags


def link_flags(enabled):
    return ["--coverage"] if enabled else []
