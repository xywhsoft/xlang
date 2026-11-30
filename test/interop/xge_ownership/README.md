# XGE ownership experiment

Run from the repository root with the delivered compiler and matching static XGE SDK. On Windows:

```powershell
New-Item -ItemType Directory -Force build/xge-ownership
release/win_x64/xl.exe build test/interop/xge_ownership/workload.xl --native-linkage static --save-temps -o build/xge-ownership/perf.exe
python test/interop/xge_ownership/sample.py --program build/xge-ownership/perf.exe --out build/xge-ownership/windows-samples
release/win_x64/xl.exe run test/interop/xge_ownership/scope_safety.xl
release/win_x64/xl.exe build test/interop/xge_ownership/scope_safety.xl --native-linkage static -o build/xge-ownership/scope-safety.exe
build/xge-ownership/scope-safety.exe
```

On Linux:

```sh
mkdir -p build/xge-ownership
release/linux_x64/xl build test/interop/xge_ownership/workload.xl --native-linkage static --save-temps -o build/xge-ownership/perf
python3 test/interop/xge_ownership/sample.py --program build/xge-ownership/perf --out build/xge-ownership/linux-samples
release/linux_x64/xl run test/interop/xge_ownership/scope_safety.xl
release/linux_x64/xl build test/interop/xge_ownership/scope_safety.xl --native-linkage static -o build/xge-ownership/scope-safety
build/xge-ownership/scope-safety
```

Each platform uses one mixed C/xlang executable with the same XGE engine and XRT allocator for every mode. Operations use the production `ShapeEx` API and a fixed 64-line path. Geometry runs on the CPU without a window or GPU. `native_c` owns a local native Shape directly. `checked_c` uses the actual resident lifetime and error APIs. The C control fails fast on errors and uses a null code owner. `xlang` uses the delivered declarations. `one_scope` passes a temporary native Shape to a synchronous C loop that reads the same resource without retaining it or calling back into xlang.

The create/drop rows measure one empty Shape per iteration. The xlang return mode moves the same managed view into its caller. The SVG rows time the native producer and disposal as well as the boundary. C adopt and copy both use one Shape scope per batch. The xlang rows use the checked Shape method once per result. The `var` case explicitly converts the boxed value back to an ordinary string before reading its byte length. The SVG checksum detects an unexpected length on both sides and an unexpected initial byte on the C side. Allocation counts include the native operation itself.

Setup and printing are outside the measured interval. The two warmup rounds are discarded. The script shuffles case order deterministically within each measured round and includes checksums, distributions and raw ticks in the report. Separate invocations sample XRT allocations and require zero net live count and bytes after the measured block. The same XRT memory debug module is enabled in the timing binary, with counter snapshots excluded from timing. Leave both output directories under `build/` so the raw samples can be inspected.

Pass `--short-loops` to additionally record whole-batch times for 0, 1, 16 and 1024 Shape ID reads. The empty loop reports a batch time without a per-operation average. The counter pass guards one allocation per ordinary `string` export and two per ordinary `bytes` export, including the existing xvalue shell. Returning either value must preserve its local allocation count.

Use matching compiler, runtime, and XGE package sources when qualifying static ownership optimizations. Pass `--static-ownership-c` the `module.c` from the build's saved temporary directory to require both optimized paths and one allocation per local Shape. The ID loop uses `xl6ForeignViewReadLoopStepV1` for initial admission. Its retained borrow calls `xgeShapeExIdGet` directly, polls for pending work, and enters the checked completion only for a failed status or pending work. The local Shape function uses an `xge_shape_ex` slot and calls `xgeShapeExDestroy` during cleanup. A returned Shape continues through the managed calling convention. `scope_safety.xl` exercises an empty loop over a closed receiver, a checked denial on the first read, a mutating loop, and local cleanup on error. It tests allocation failure when the runtime supplies memory fault injection.

`leaf_status_runtime.c` links directly with the matching compiler runtime. It checks pending cleanup after a successful status, first-failure precedence when both the status and cleanup fail, cleanup failure without a diagnostic, and restoration of an existing diagnostic.
