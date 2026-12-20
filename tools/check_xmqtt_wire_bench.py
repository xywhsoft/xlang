"""Compare the pinned xmqtt wire binding with the same native calls in C."""

import argparse
from functools import partial
import json
import os
from pathlib import Path
import subprocess

from check_xjwt import run, sha256
from check_xjwt_bench import MODES, summarize
from check_xmqtt_wire import BASELINE, PACKAGE


WORKLOADS = ("variable_integer", "fixed_header", "frame_range", "binary_range", "binary_write")
PROPERTIES = ("read_reusing_table", "measure", "write", "open_read_close")
CODECS = ("read311", "read5", "measure5", "write311", "write5", "open_read5_close")
NEGOTIATION = ("negotiate_decoded", "negotiate_property_overrides", "outbound_size_check", "open_negotiate_close")
SESSION = ("incoming_qos2", "publish_qos1", "open_capture_end", "create_open_capture_end_close")
IMAGE = ("image_size", "image_write", "image_restore_and_close", "create_reader_restore_and_close")
JOURNAL = ("journal_info", "journal_append_sync", "journal_replay", "journal_initialize_close")


def bench(xl, out, timeout, properties=False, codecs=False, negotiation=False, session=False, image=False,
          journal=False, handoff=False):
    baseline = json.loads(BASELINE.read_bytes())
    package = xl.parent / "extlibs/xmqtt"
    header = package / "vendor/xmqtt.h"
    if sha256(header) != baseline["products"]["xmqtt"]["implementationHeader"]["sha256"]:
        raise ValueError("the staged native xmqtt implementation differs from the upstream baseline")
    env = dict(os.environ)
    env.pop("XLANG_PACKAGE_PATH", None)
    run_command = partial(run, timeout=timeout)
    source = PACKAGE / "bench"
    if handoff:
        sources = [source / "handoff_workload.xl", source / "reference.c", source / "handoff_reference.c"]
        workloads = ("ws_handoff_defaults",)
        group_sizes = (20000,)
        library_path = "PATH" if os.name == "nt" else "LD_LIBRARY_PATH"
        env[library_path] = os.pathsep.join(filter(None, (str(package / "native"), env.get(library_path))))
    elif journal:
        sources = [source / "journal_workload.xl", source / "reference.c", source / "journal_reference.c"]
        workloads = JOURNAL
        group_sizes = (5000, 64, 128, 32)
    elif image:
        sources = [source / "session_image_workload.xl", source / "reference.c", source / "session_image_reference.c"]
        workloads = IMAGE
        group_sizes = (5000, 5000, 1000, 1000)
    elif session:
        sources = [source / "session_workload.xl", source / "reference.c", source / "session_reference.c"]
        workloads = SESSION
        group_sizes = (5000, 5000, 5000, 1000)
    elif negotiation:
        sources = [source / "negotiation_workload.xl", source / "reference.c", source / "negotiation_reference.c"]
        workloads = NEGOTIATION
        group_sizes = (20000, 20000, 20000, 5000)
    elif codecs:
        sources = [source / "codec_workload.xl", source / "reference.c", source / "codec_reference.c"]
        workloads = CODECS
        group_sizes = (20000,) * (len(workloads) - 1) + (5000,)
    elif properties:
        sources = [source / "properties_workload.xl", source / "reference.c", source / "property_reference.c"]
        workloads = PROPERTIES
        group_sizes = (20000, 20000, 20000, 5000)
    else:
        sources = [source / "workload.xl", source / "reference.c"]
        workloads = WORKLOADS
        group_sizes = (20000,) * len(workloads)
    flags = [*sources, "--inc-path", source, "--inc-path", package / "include"]
    out.mkdir(parents=True, exist_ok=False)
    aot = out / ("xmqtt-bench.exe" if os.name == "nt" else "xmqtt-bench")
    input_report = out / "aot-input.json"
    run_command([xl, "build", *flags, "--input-report", input_report, "-o", aot], out, env)
    inputs = json.loads(input_report.read_bytes())
    paths = {Path(item["path"]).resolve() for item in inputs["files"]}
    required = {header, package / "xlang.package.json", source / "reference.c"}
    if handoff:
        required.update((*sources, package / "src/attach.xl", package / "native/client.c"))
    if properties:
        required.update((package / "native/properties.c", source / "property_reference.c"))
    if codecs:
        required.update((package / "native/packet.c", source / "codec_reference.c"))
    if negotiation:
        required.update((package / "native/negotiation.c", source / "negotiation_reference.c"))
    if session:
        required.update((package / "native/negotiation.c", package / "native/session.c", source / "session_reference.c"))
    if image:
        required.update((package / "native/session.c", package / "native/session_image.c", source / "session_image_reference.c"))
    if journal:
        required.update((package / "native/journal.c", source / "journal_reference.c"))
    if not inputs["complete"] or inputs.get("XLANG_PACKAGE_PATH") or required - paths:
        raise ValueError("the benchmark did not use the audited xmqtt package and C reference")
    report = {"upstreamRevision": baseline["revision"], "compilerSha256": sha256(xl),
              "nativeImplementationSha256": sha256(header), "aotSha256": sha256(aot),
              "aotInputReportSha256": sha256(input_report), "runs": {}}
    for execution, command in (("aot", [aot]), ("jit", [xl, "run", *flags, "--"])):
        for first, label in enumerate(MODES):
            name = f"{execution}-{label}-first"
            output = "\n".join(run_command([*command, str(first), str(workload)], out, env)
                               for workload in range(len(workloads)))
            report["runs"][name] = summarize(output, first, workloads=workloads,
                                             group_sizes=group_sizes, checksums=(1,) * len(workloads))
            (out / f"{name}.log").write_text(output + "\n", encoding="utf-8")
            print(f"{name}: {16 * len(workloads)} timing samples and {2 * len(workloads)} heap samples verified", flush=True)
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", type=Path, required=True, help="real compiler next to the staged xmqtt package")
    parser.add_argument("--out", type=Path, required=True)
    group = parser.add_mutually_exclusive_group()
    group.add_argument("--properties", action="store_true", help="measure MQTT 5 property operations")
    group.add_argument("--codecs", action="store_true", help="measure both MQTT packet codecs")
    group.add_argument("--negotiation", action="store_true", help="measure negotiation and outbound constraint checks")
    group.add_argument("--session", action="store_true", help="measure connection lifecycle and QoS state changes")
    group.add_argument("--image", action="store_true", help="measure writing and restoring session checkpoints")
    group.add_argument("--handoff", action="store_true", help="measure native WS handoff configuration defaults")
    group.add_argument("--journal", action="store_true", help="measure file-backed transaction journals")
    parser.add_argument("--timeout", type=int, default=120)
    args = parser.parse_args()
    if args.timeout <= 0:
        parser.error("--timeout must be positive")
    try:
        out = args.out.resolve()
        result = bench(args.xl.resolve(), out, args.timeout, properties=args.properties,
                       codecs=args.codecs, negotiation=args.negotiation, session=args.session, image=args.image,
                       journal=args.journal, handoff=args.handoff)
        report = out / "summary.json"
        report.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
        print(report)
    except (OSError, ValueError, KeyError, RuntimeError, subprocess.TimeoutExpired) as error:
        parser.exit(1, f"xmqtt wire benchmark failed: {error}\n")


if __name__ == "__main__":
    main()
