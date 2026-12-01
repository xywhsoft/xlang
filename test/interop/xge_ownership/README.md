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

The create/drop rows measure one empty Shape per iteration. In a qualified static executable the return mode hands off the native pointer through an internal result carrier. Callers that use the managed ABI materialize the control at that boundary. The SVG rows include native production and disposal. C adopt and copy use one Shape scope per batch. The `var` case includes the explicit conversion back to `string` before reading its byte length. Allocation counts include the native operation itself.

Setup and printing are outside the measured interval. The two warmup rounds are discarded. The script shuffles case order deterministically within each measured round and includes checksums, distributions and raw ticks in the report. Separate invocations sample XRT allocations and require zero net live count and bytes after the measured block. The same XRT memory debug module is enabled in the timing binary, with counter snapshots excluded from timing. Leave both output directories under `build/` so the raw samples can be inspected.

Pass `--short-loops` to record whole-batch times for 0, 1, 16 and 1024 Shape ID reads. The empty loop reports a batch time. The counter pass guards one allocation for each `string` export. Qualified static local and forwarded `bytes` reads use one allocation for the payload. Calls that require a managed result allocate the xvalue shell.

Use matching compiler, runtime, and XGE package sources. Pass the saved `module.c` as `--static-ownership-c` to verify the optimized C and allocation counts. Retained ID reads inline the two safe-point loads. Bounds reads keep their checked error scopes. Local owners use `xge_shape_ex` slots and call `xgeShapeExDestroy` on cleanup. The SVG text binding specifies the audited UTF-8 contract, and temporary string-to-`var` conversion transfers the owned allocation. `scope_safety.xl` covers multiple read sites and loops, empty and closed receivers, local mutation, mixed escape, internal return, read-only indexing and managed admission failure. Fault injection runs when the runtime provides the memory debug module.

The local write/read row compares an audited Shape ID update followed by an ID read. The separate native lifecycle timings measure creation, destruction, and an empty checked error scope in three batches. Use the phase timings to identify where time is spent. The standalone round-trip row measures the actual combined path.

Static ownership checks also require variable indexing of local bytes, native bytes forwarding, and zero reallocation requests when the terminated SVG allocation enters `var`. The bytes return fault probe forces a managed comparison and injects a shell allocation failure after the native allocation succeeds.

`leaf_status_runtime.c` links directly with the matching compiler runtime. It checks pending cleanup after a successful status, first-failure precedence when both the status and cleanup fail, cleanup failure without a diagnostic, and restoration of an existing diagnostic.
