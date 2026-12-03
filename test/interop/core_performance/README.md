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
