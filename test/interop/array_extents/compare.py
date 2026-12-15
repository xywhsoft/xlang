"""Compare two Windows xlang compilers against C within each XGE process."""
import argparse
import ctypes
import hashlib
import json
import re
import shutil
import statistics
import subprocess
from pathlib import Path


def measure(text, lanes, count, paths):
    clock = int(re.search(r"^clock (\d+)$", text, re.M)[1])
    ticks = [[] for _ in range(lanes)]
    for i, (index, size, value) in enumerate(re.findall(r"^sample 383 (\d+) (\d+) (\d+)$", text, re.M)):
        lane = int(index)
        if int(size) != paths or lane >= lanes or len(ticks[lane]) != i // lanes:
            raise ValueError("invalid extent sample rotation or batch size")
        ticks[lane].append(int(value))
    if clock <= 0 or any(len(row) != count or min(row) <= 0 for row in ticks):
        raise ValueError("incomplete extent measurements")
    # Each rotation visits each lane once. DLL lanes interleave two builds.
    stride = lanes // 3
    ratios = [statistics.median(x / c for x, c in zip(ticks[stride+j], ticks[2*stride+j]))
              for j in range(stride)]
    return [statistics.median(row) * 1e9 / clock / paths for row in ticks], ratios


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("before", type=Path, help="directory containing the baseline xl.exe")
    parser.add_argument("after", type=Path, help="directory containing the candidate xl.exe")
    parser.add_argument("output", type=Path, help="new directory for logs and binaries")
    parser.add_argument("--core", type=int, help="Windows logical processor index")
    parser.add_argument("--paths", type=int, default=24, help="paths per timed batch (default 24)")
    parser.add_argument("--jit-control-offset", type=int, metavar="N",
                        help="only run JIT, placing the C control at offset N modulo 64 (Windows x64)")
    reads = parser.add_mutually_exclusive_group()
    reads.add_argument("--indexed", action="store_true", help="read the offset table by signed index")
    reads.add_argument("--endpoints", action="store_true", help="read just the first and last offsets")
    reads.add_argument("--resize-only", action="store_true", help="resize and fold lengths without writing items")
    reads.add_argument("--two-pass", action="store_true", help="rewrite an offset between two full traversals")
    reads.add_argument("--repeated", action="store_true", help="repeat the rewrite and weighted traversal 24 times")
    args = parser.parse_args()
    offset = args.jit_control_offset
    if offset is not None and not 0 <= offset < 64:
        parser.error("the JIT control offset must be between 0 and 63")
    if not 1 <= args.paths <= 1_000_000:
        parser.error("--paths must be between 1 and 1000000")
    if args.core is not None:
        kernel = ctypes.WinDLL("kernel32", use_last_error=True)
        kernel.SetProcessAffinityMask.argtypes = [ctypes.c_void_p, ctypes.c_size_t]
        if not 0 <= args.core < 64 or not kernel.SetProcessAffinityMask(-1, 1 << args.core):
            parser.error("unavailable logical processor")
    root = Path(__file__).resolve().parent
    out = args.output.resolve()
    compilers = {"before": args.before.resolve(), "after": args.after.resolve()}
    hashes = {label: {name: hashlib.sha256((folder / name).read_bytes()).hexdigest()
                      for name in ("xl.exe", "xl.dll", "xlc.dll", "xge.dll")}
              for label, folder in compilers.items()}
    for name in ("xl.exe", "xl.dll", "xge.dll"):
        if hashes["before"][name] != hashes["after"][name]:
            parser.error(f"mismatched {name}")
    out.mkdir(parents=True)
    shutil.copyfile(compilers["before"] / "xge.dll", out / "xge.dll")
    for name in ("api.xl", "reference.c", "xlang.package.json"):
        shutil.copyfile(root / name, out / name)
    # The shared build cannot contain the CLI driver. Compile the same batch.
    source = root / "workload.xl"
    body = source.read_text(encoding="utf8")
    if args.paths != 24:
        if body.count("int paths = 24") != 1:
            parser.error("unexpected workload batch size")
        body = body.replace("int paths = 24", f"int paths = {args.paths}")
    name = "traversal"
    if args.indexed or args.endpoints or args.resize_only or args.two_pass or args.repeated:
        traversal = "for offset in offsets\n        hash += offset\n    end"
        if body.count(traversal) != 1:
            parser.error("unexpected workload traversal")
        if args.indexed:
            name = "indexed"
            body = body.replace(traversal, "for i in range(n)\n        hash += offsets[i]\n    end")
        else:
            if args.two_pass or args.repeated:
                name = "repeated" if args.repeated else "two_pass"
                second = "offsets[0] = hash & 255\n    for offset in offsets\n        hash += offset * 3\n    end"
                if args.repeated:
                    nested = "\n    ".join(second.splitlines())
                    second = "for pass in range(24)\n        " + nested + "\n    end"
                checksum = "171261503" if args.repeated else "58246727"
                body = body.replace(traversal, traversal + "\n    " + second).replace("53333249", checksum)
            elif args.resize_only:
                name = "resize_only"
                fill = "    for i in range(n)\n        offsets[i] = i + 4096\n    end\n"
                if body.count(fill) != 1:
                    parser.error("unexpected workload writes")
                body = body.replace(fill, "").replace(traversal, "").replace("53333249", "51691328")
            else:
                name = "endpoints"
                body = body.replace(traversal, "hash += offsets[0] + offsets[-1]")
                body = body.replace("53333249", "51699902")
            reference = out / "reference.c"
            reference.write_text(f"#define XGE_EXTENT_{name.upper()} 1\n" + reference.read_text(encoding="utf8"),
                                 encoding="utf8")
    if offset is not None:
        reference = out / "reference.c"
        reference.write_text(f'#define XGE_CONTROL_OFFSET "{offset}"\n' + reference.read_text(encoding="utf8"),
                             encoding="utf8")
    if name != "traversal" or args.paths != 24 or offset is not None:
        source = out / (name + ".xl")
        source.write_text(body, encoding="utf8")
    library = out / "library.xl"
    library.write_text(body.split("func main(")[0], encoding="utf8")

    def run(tag, *command):
        log = out / (tag + ".log")
        with log.open("wb") as stream:
            subprocess.run(command, stdout=stream, stderr=subprocess.STDOUT, check=True, timeout=180)
        return log.read_text(encoding="utf8", errors="replace")

    host = out / "host.exe"
    if offset is None:
        run("gcc", "gcc", "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror",
            f"-DXGE_EXTENT_PATHS={args.paths}", root / "dll_host.c", "-o", host)
        for label, folder in compilers.items():
            run(label + "-aot", folder / "xl.exe", "build", source, "-o", out / (label + ".exe"))
            run(label + "-dll", folder / "xl.exe", "build", library, "-shared", "-o", out / (label + ".dll"))
    order = ["before", "after", "after", "before", "after", "before", "before", "after"]
    report = {"sha256": hashes, "core": args.core, "indexed": args.indexed,
              "endpoints": args.endpoints, "resizeOnly": args.resize_only, "twoPass": args.two_pass,
              "repeated": args.repeated, "paths": args.paths, "nsPerPath": {}, "xlangOverCachedC": {}}
    if offset is not None:
        report["jitControlOffset"] = offset
    for mode in (("dll", "aot", "jit") if offset is None else ("jit",)):
        rows = {label: [] for label in compilers}
        ratios = {label: [] for label in compilers}
        if mode == "dll":
            for i, first in enumerate(order):
                pair = [first, "after" if first == "before" else "before"]
                text = run(f"dll-{i}", host, *(out / (label + ".dll") for label in pair))
                if "DLLs unloaded" not in text:
                    raise ValueError("missing retirement check")
                medians, paired = measure(text, 6, 15, args.paths)
                for j, label in enumerate(pair):
                    rows[label].append(medians[j::2])
                    ratios[label].append(paired[j])
        else:
            for i, label in enumerate(order + order[::-1]):
                cmd = [out / (label + ".exe")] if mode == "aot" else [compilers[label] / "xl.exe", "run", source]
                text = run(f"{mode}-{label}-{i}", *cmd)
                if "XGE_EXTENTS_OK" not in text:
                    raise ValueError("missing XGE checksum confirmation")
                if offset is not None and re.findall(r"^native (\d+)$", text, re.M) != [str(offset)]:
                    raise ValueError(f"unexpected native function offset for {label}")
                medians, paired = measure(text, 3, 13, args.paths)
                rows[label].append(medians)
                ratios[label].append(paired[0])
        result = {label: [round(statistics.median(col), 3) for col in zip(*samples)]
                  for label, samples in rows.items()}
        report["nsPerPath"][mode] = result
        report["xlangOverCachedC"][mode] = {
            label: round(statistics.median(samples), 6) for label, samples in ratios.items()}
        print(mode, result)
    (out / "summary.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf8")


if __name__ == "__main__":
    main()
