"""Measure the repeated XGE workload's emitted weighted fold at matched JIT addresses."""
import argparse
import ctypes
import json
import re
import statistics
import subprocess
from pathlib import Path


def kernels(code, version):
    # Keep the emitted arithmetic, both queue observations and their branches.
    # Only the enclosing function, checked fallback and caller are replaced.
    start = code.index("#define xlir_", code.index("extern void* volatile const xl6DeferredCleanupJitHeadV1;"))
    yield code[start:code.index("#define xlir_leaf_cleanup_head", start)]
    for alias in re.findall(r"^#define xlir_jump_if_leaf_cleanup_\w+\(label\) xlir_jump_on_leaf_cleanup.*$",
                            code, re.M):
        yield alias
    start = code.rindex("#define xlir_array_step(")
    loop = code[start:code.index("\n      }", start)]
    accumulator = re.search(r"xlir_array_step\(xlir_ordinal\) (s\d+) =", loop)[1]
    limit, cursor = re.search(r"if \(\((s\d+)-(s\d+)\)&1\)", loop).groups()
    header = re.search(r"^(array_pair_\d+):;", loop, re.M)[1]
    retry, fail = re.search(r"(array_retry_\d+)=true; goto (b\d+);", loop).groups()
    done, = set(re.findall(r"goto (b\d+);", loop)) - {fail}
    for position in range(16):
        yield f'''static int64_t {version}_{position}(int64_t* array_items, int n, int rounds) {{
    int64_t {accumulator}=0, {limit}=n;
    bool {retry};
    if (!rounds) return (uintptr_t)&&{header};
    do {{
        int64_t {cursor}=0;
        __asm__ __volatile__(".p2align 6,0x90\\n\\t.space {position*4},0x90");
{loop}
{fail}: abort();
{done}:;
    }} while (--rounds);
    return {accumulator};
}}'''
    yield "#undef xlir_jump_on_leaf_cleanup\n#undef xlir_jump_if_leaf_cleanup_empty"
    yield "#undef xlir_jump_if_leaf_cleanup_pending"


HEADER = r'''#include <windows.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#if !defined(__TINYC__) || !defined(_WIN32) || !defined(__x86_64__) || !defined(XL6_TCC_JIT_DATA_IMPORTS)
#error This benchmark requires the Windows x64 TinyCC JIT data import path
#endif
typedef unsigned long long Count;
typedef BOOL (WINAPI *Cycles)(HANDLE,Count*);
typedef int64_t (*Kernel)(int64_t*,int,int);
__declspec(dllimport) extern void* volatile const xl6DeferredCleanupJitHeadV1;'''

DRIVER = r'''
int main(void) {
    int64_t a[384];
    for (int i=0;i<384;++i) a[i]=i+4096;
    Cycles ticks=(Cycles)GetProcAddress(GetModuleHandleA("kernel32.dll"),"QueryThreadCycleTime");
    HANDLE thread=GetCurrentThread();
    if (!ticks) abort();
    for (int i=0;i<32;++i) {
        printf("offset %d %d\n",i,(int)(table[i](a,383,0)&63));
        for (int n=1;n<=384;++n)
            if (table[i](a,n,1)!=3LL*(8192+n-1)*n/2) abort();
    }
    for (int pass=0;pass<18;++pass) for (int i=0;i<16;++i) {
        int position=(pass*3+i*5)%16;
        int n=pass&2 ? 383 : 384;
        for (int j=0;j<2;++j) {
            int lane=pass&1 ? 1-j : j;
            Kernel call=table[position*2+lane];
            Count start,end;
            if (!ticks(thread,&start)) abort();
            int64_t value=call(a,n,1300);
            if (!ticks(thread,&end) || end<=start || value!=1300LL*3*(8192+n-1)*n/2) abort();
            if (pass>=2) printf("sample %d %d %d %llu\n",pass,position,lane,end-start);
        }
    }
    return 0;
}'''


def summarize(text):
    offsets = {int(i): int(pos) for i, pos in re.findall(r"^offset (\d+) (\d+)$", text, re.M)}
    if len(set(offsets.values())) != 16 or any(offsets[2*i] != offsets[2*i+1] for i in range(16)):
        raise ValueError("unmatched or repeated code positions")
    counts = {(int(p), int(i), int(v)): int(t)
              for p, i, v, t in re.findall(r"^sample (\d+) (\d+) (\d+) (\d+)$", text, re.M)}
    if len(counts) != 16 * 16 * 2:
        raise ValueError("incomplete cycle measurements")
    savings = [statistics.median(100 * (1 - counts[p, i, 1] / counts[p, i, 0])
                                 for p in range(2, 18)) for i in range(16)]
    return dict(offsets=[offsets[2*i] for i in range(16)], savingPct=savings,
                faster=sum(s > 0 for s in savings), medianSavingPct=statistics.median(savings))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("before", type=Path)
    parser.add_argument("after", type=Path)
    parser.add_argument("workload", type=Path, help="repeated.xl from compare.py --repeated")
    parser.add_argument("output", type=Path)
    parser.add_argument("--cores", type=int, nargs="+", required=True)
    args = parser.parse_args()
    out = args.output.resolve()
    out.mkdir(parents=True)
    parts = [HEADER]
    for name, home in (("before", args.before), ("after", args.after)):
        path = out / (name + ".c")
        subprocess.run([home.resolve() / "xl.exe", "cgen", args.workload.resolve(), "--emit", path],
                       check=True, timeout=180)
        parts.extend(kernels(path.read_text(encoding="utf8"), name))
    order = [f"{v}_{i}" for i in range(16) for v in ("before", "after")]
    parts.extend(["static Kernel table[]={" + ",".join(order) + "};", DRIVER])
    source = out / "measure.c"
    source.write_text("\n".join(parts), encoding="utf8")
    kernel = ctypes.WinDLL("kernel32")
    kernel.SetProcessAffinityMask.argtypes = [ctypes.c_void_p, ctypes.c_size_t]
    results = {}
    for core in args.cores:
        if not 0 <= core < 64 or not kernel.SetProcessAffinityMask(-1, 1 << core):
            parser.error("unavailable logical processor")
        log = out / f"{core}.log"
        with log.open("wb") as stream:
            subprocess.run([args.before.resolve() / "xl.exe", "run", source], stdout=stream,
                           stderr=subprocess.STDOUT, check=True, timeout=180)
        results[core] = summarize(log.read_text(encoding="utf8"))
        print(core, results[core]["faster"], "of 16 faster", results[core]["medianSavingPct"])
    (out / "summary.json").write_text(json.dumps(results, indent=2) + "\n", encoding="utf8")


if __name__ == "__main__":
    main()
