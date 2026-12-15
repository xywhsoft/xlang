# xlang and handwritten C

Each run measures handwritten C and xlang in the same mixed-language process. Both implementations use the same inputs, allocator and work counts. The four workloads cover a fixed-step scalar loop, a scan of an owned C byte buffer, short-lived `var` text, and traversal of a private integer array. The C array uses stack storage. Its comparison includes the cost of xlang's container representation as well as traversal.

From the repository root, using a compiler and SDK built from the same revision:

```powershell
$xl = 'release/win_x64/xl.exe'
$case = 'test/interop/core_performance/workload.xl'
& $xl build $case --native-linkage static -o build/core-performance.exe
& build/core-performance.exe > build/core-performance-aot.log
& $xl run $case --native-linkage dynamic > build/core-performance-jit.log
python test/interop/core_performance/report.py build/core-performance-aot.log
python test/interop/core_performance/report.py build/core-performance-jit.log
```

Use `--native-linkage dynamic` with `build` to measure dynamic AOT. Keep the host and compiler configuration fixed when comparing revisions. Each run uses two warmups and nine measured pairs with alternating order. The checksum must agree in each pair. The separate allocation pass uses 256 inputs or outer iterations and reports XRT allocations when its memory debugger is enabled. The normalized timing units are one scalar iteration, one byte read, one string result, and one array element read, respectively.

## Comparing two Win64 compilers

From the repository root, pass two SDK directories with matching `xl.exe` and
`xl.dll`, a fresh output directory and available logical processor indices.

```powershell
python -B test/interop/core_performance/compare.py F:/baseline F:/candidate F:/core-results --cores 6 8 10 --pairs 8
```

Each pair runs a static executable, the JIT and a real shared library in
fresh processes. The order of the two compilers alternates. The C provider
is source in this package, so static and dynamic CLI builds can yield
identical executables. The DLL test replaces only the main signature with an
export, calls it, retires the runtime and unloads the DLL. It times the same
loops inside the module. Process startup, DLL loading and retirement are
outside each timed interval.

The harness requires XRT allocation counters. Each 256-iteration counter
pass must show one buffer for the byte scan and 256 for short text, with
balanced frees and no reallocations in either language. All logs and
`results.json` stay under the requested directory. Each summary column is
the median of per-process results. The median of ratios can differ from the
ratio of medians. Compare raw C and xlang times as well as the ratios.

For a DLL-only comparison, add `--dll-control-offset 16`. Repeat at 0, 32
and 48 in separate output directories. Padding precedes the native
functions. Every process must report the requested text producer and C
control offsets modulo 64, and the two allocator offsets must match across
builds. The offset array records the producer, control, malloc and free in
that order. Other code can still move.

## Testing ownership failures

With a matching compiler and runtime SDK, GCC and an empty output directory,
run the following from the repository root. Repeat with `-O2`.

```powershell
$homeDir = 'release/win_x64'
$case = 'test/interop/core_performance'
$out = 'build/core-ownership'
New-Item -ItemType Directory -Force $out | Out-Null
& "$homeDir/xl.exe" cgen "$case/workload.xl" --emit "$out/workload.c"
Copy-Item "$homeDir/xl.dll" $out
gcc -std=c11 -O0 -I. "-I$homeDir" "-I$out" "-I$homeDir/include/__xl_runtime" "-I$homeDir/include" "-I$case" "$case/ownership_host.c" "$case/reference.c" "$homeDir/xl.dll" -o "$out/owner.exe"
& "$out/owner.exe"
```

The host injects a rejected call entry or a failed deferred callback with
and without a diagnostic. It checks the exact producer pointer and drop
count, including failure on a later iteration after a successful text return.
The host calls the generated internal function for `runXlang` directly.

Set `$tcc` to the TinyCC bootstrap executable. For an external host linked against `xl.def`, declare
`XL6_FOREIGN_API` as `__declspec(dllimport)` before the runtime headers and
generated C. The fixture does this for Win64 TinyCC. If compiling the
generated translation unit separately, pass
`'-DXL6_FOREIGN_API=__declspec(dllimport)'` when compiling that unit too.
This selects the data import for the deferred cleanup queue. The regular
xlang CLI configures its own JIT and embedded runtime linkage.

```powershell
& $tcc "-B$PWD/res/tcc/win64/x86_64" -I. "-I$homeDir" "-I$out" "-I$homeDir/include/__xl_runtime" "-I$homeDir/include" "-I$case" "$case/ownership_host.c" "$case/reference.c" "$homeDir/xl.def" -o "$out/owner-tcc.exe"
& "$out/owner-tcc.exe"
```
