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


def measure(text, lanes, count):
    clock = int(re.search(r"^clock (\d+)$", text, re.M)[1])
    ticks = [[] for _ in range(lanes)]
    for index, value in re.findall(r"^sample 383 (\d+) 24 (\d+)$", text, re.M):
        ticks[int(index)].append(int(value))
    if any(len(row) != count or min(row) <= 0 for row in ticks):
        raise ValueError("incomplete extent measurements")
    return [statistics.median(row) * 1e9 / clock / 24 for row in ticks]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("before", type=Path, help="directory containing the baseline xl.exe")
    parser.add_argument("after", type=Path, help="directory containing the candidate xl.exe")
    parser.add_argument("output", type=Path, help="new directory for logs and binaries")
    parser.add_argument("--core", type=int, help="Windows logical processor index")
    parser.add_argument("--indexed", action="store_true", help="read the offset table by signed index")
    args = parser.parse_args()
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
    if args.indexed:
        body = source.read_text(encoding="utf8")
        traversal = "for offset in offsets\n        hash += offset"
        if body.count(traversal) != 1:
            parser.error("unexpected workload traversal")
        source = out / "indexed.xl"
        source.write_text(body.replace(traversal, "for i in range(n)\n        hash += offsets[i]"),
                          encoding="utf8")
    library = out / "library.xl"
    library.write_text(source.read_text(encoding="utf8").split("func main(")[0], encoding="utf8")

    def run(tag, *command):
        log = out / (tag + ".log")
        with log.open("wb") as stream:
            subprocess.run(command, stdout=stream, stderr=subprocess.STDOUT, check=True, timeout=180)
        return log.read_text(encoding="utf8", errors="replace")

    host = out / "host.exe"
    run("gcc", "gcc", "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", root / "dll_host.c", "-o", host)
    for label, folder in compilers.items():
        run(label + "-aot", folder / "xl.exe", "build", source, "-o", out / (label + ".exe"))
        run(label + "-dll", folder / "xl.exe", "build", library, "-shared", "-o", out / (label + ".dll"))
    order = ["before", "after", "after", "before", "after", "before", "before", "after"]
    report = {"sha256": hashes, "core": args.core, "indexed": args.indexed, "nsPerPath": {}}
    for mode in ("dll", "aot", "jit"):
        rows = {label: [] for label in compilers}
        if mode == "dll":
            for i, first in enumerate(order):
                pair = [first, "after" if first == "before" else "before"]
                text = run(f"dll-{i}", host, *(out / (label + ".dll") for label in pair))
                if "DLLs unloaded" not in text:
                    raise ValueError("missing retirement check")
                medians = measure(text, 6, 15)
                for j, label in enumerate(pair):
                    rows[label].append(medians[j::2])
        else:
            for i, label in enumerate(order + order[::-1]):
                cmd = [out / (label + ".exe")] if mode == "aot" else [compilers[label] / "xl.exe", "run", source]
                text = run(f"{mode}-{label}-{i}", *cmd)
                if "XGE_EXTENTS_OK" not in text:
                    raise ValueError("missing XGE checksum confirmation")
                rows[label].append(measure(text, 3, 13))
        result = {label: [round(statistics.median(col), 3) for col in zip(*samples)]
                  for label, samples in rows.items()}
        report["nsPerPath"][mode] = result
        print(mode, result)
    (out / "summary.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf8")


if __name__ == "__main__":
    main()
