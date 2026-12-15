"""Compare an unshared XLIR C baseline with a compiler that shares error exits."""
import argparse
import ctypes
import json
import re
import statistics
import subprocess
import time
from pathlib import Path


def workload():
    for n in range(96):
        resize = "    assert data.resize(size)\n" if n % 2 == 0 else ""
        write = "data[j] = j + bias" if resize else "assert data.append(j + bias)"
        yield f'''export "check_{n}" func sum_{n}(int size, int bias) as int
    array<int> data = array<int>[]
{resize}    for j in range(size)
        {write}
    end
    int total = 0
    for item in data
        total += item
    end
    if size > 0 then data[0] = total end
    for item in data
        total += item * 3
    end
    return total
end
'''


def compare(original, candidate):
    """Expand each new jump once. Everything else must match line by line."""
    before = original.splitlines()
    after = candidate.splitlines()
    labels = {}
    pos = shared = 0
    for index, line in enumerate(after):
        if line.startswith("}"):
            labels.clear()
        label = re.fullmatch(r"(b\d+):;", line)
        if label:
            labels[label[1]] = index + 1
        if pos < len(before) and line == before[pos]:
            pos += 1
            continue
        jump = re.fullmatch(r"    goto (b\d+);", line)
        start = labels.get(jump[1]) if jump else None
        if start is None or not after[start].startswith("    { xerror* original = xrtTakeError();"):
            raise ValueError(f"unexpected generated change on line {index + 1}")
        for offset in range(start, index):
            if pos >= len(before) or before[pos] != after[offset]:
                raise ValueError(f"unwind differs at baseline line {pos + 1}")
            pos += 1
            if re.fullmatch(r"    return \(xlir_result_i64\)\{ false \};", after[offset]):
                break
        else:
            raise ValueError(f"nonterminal unwind at line {start + 1}")
        shared += 1
    if not shared or pos != len(before):
        raise ValueError("missing baseline code or no shared unwinds")
    return shared


def compile_times(home, sources, core):
    """Time only tcc_compile_string with fresh states in one Windows process."""
    kernel = ctypes.WinDLL("kernel32")
    kernel.SetProcessAffinityMask.argtypes = [ctypes.c_void_p, ctypes.c_size_t]
    if not 0 <= core < 64 or not kernel.SetProcessAffinityMask(-1, 1 << core):
        raise ValueError("unavailable logical processor")
    lib = ctypes.CDLL(str(home / "xlc.dll"))
    lib.tcc_new.restype = ctypes.c_void_p
    lib.tcc_delete.argtypes = [ctypes.c_void_p]
    lib.tcc_delete.restype = lib.tcc_set_lib_path.restype = None
    lib.tcc_set_output_type.argtypes = [ctypes.c_void_p, ctypes.c_int]
    for method in (lib.tcc_add_include_path, lib.tcc_set_lib_path, lib.tcc_compile_string):
        method.argtypes = [ctypes.c_void_p, ctypes.c_char_p]
    root = Path(__file__).resolve().parents[3]
    pairs = []
    for i in range(34):
        pair = [0, 0]
        for lane in (i % 2, 1 - i % 2):
            state = lib.tcc_new()
            if not state:
                raise MemoryError("tcc_new")
            try:
                lib.tcc_set_lib_path(state, (root / "res/tcc/win64/x86_64").as_posix().encode())
                if lib.tcc_add_include_path(state, (home / "include").as_posix().encode()):
                    raise RuntimeError("TCC include path failed")
                if lib.tcc_set_output_type(state, 3):  # TCC_OUTPUT_OBJ
                    raise RuntimeError("TCC object output failed")
                start = time.perf_counter_ns()
                status = lib.tcc_compile_string(state, sources[lane])
                pair[lane] = time.perf_counter_ns() - start
                if status:
                    raise RuntimeError("generated C failed to compile")
            finally:
                lib.tcc_delete(state)
        if i >= 2:
            pairs.append(pair)
    return dict(core=core, pairedNs=pairs,
                medianSavingPct=statistics.median(100 * (1 - b / a) for a, b in pairs))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("before", type=Path)
    parser.add_argument("after", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--core", type=int, help="also time the Windows TCC backend on this logical CPU")
    args = parser.parse_args()
    out = args.output.resolve()
    out.mkdir(parents=True)
    source = "".join(workload())
    (out / "sized.xl").write_text(source, encoding="utf8")
    # For size 7, replacing the first item by the sum gives 7 * sum - 3 * bias.
    checks = "".join(f"assert sum_{n}(7,{n}) == {147 + 46*n}\n" for n in range(96))
    (out / "many_run.xl").write_text(source + checks, encoding="utf8")
    generated = []
    for name, folder in (("before", args.before), ("after", args.after)):
        xl = folder.resolve() / "xl.exe"
        dest = out / (name + ".c")
        subprocess.run([xl, "run", out / "many_run.xl"], check=True, timeout=180)
        subprocess.run([xl, "cgen", out / "sized.xl", "--emit", dest], check=True, timeout=180)
        generated.append(dest.read_bytes())
    result = dict(bytes=list(map(len, generated)), shared=compare(*(c.decode("utf8") for c in generated)))
    if args.core is not None:
        result["tcc"] = compile_times(args.before.resolve(), generated, args.core)
    (out / "summary.json").write_text(json.dumps(result, indent=2) + "\n", encoding="utf8")
    print(result["bytes"], result["shared"], "shared unwinds")


if __name__ == "__main__":
    main()
