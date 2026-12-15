# XGE path offsets and private array reads

On Windows x64 use two compiler directories with the same CLI, runtime,
XGE DLL and matching SDK and extension packages. Change only the compiler.
The runner needs Python 3 and GCC. Use a fresh output directory for each run.

```powershell
python test/interop/array_extents/compare.py D:/baseline/win_x64 D:/candidate/win_x64 build/extent-samples --core 0
```

Add `--indexed` to use `for i in range(n)` and `offsets[i]` in the final
sum. The runner saves this version as `indexed.xl` in the output directory.
Both modes keep the XGE input, C controls, access order and checksum fixed.
In the indexed mode, the compiler can prove that the cursor starts at
zero and advances by one. On the private read path it checks the span
once and keeps both cleanup polls per element. If the loop outlasts the
array, the first invalid read takes the normal checked path. The default
iteration mode provides a control for changes unrelated to indexing.
For a private integer accumulator, the indexed loop can process pairs in
order. An odd range enters at the second item of the first pair. A pending
callback still sees exactly the updates completed before its own poll.

Use `--endpoints` instead of `--indexed` to measure a private array builder
without a readback loop. All three lanes fill the same table and fold its
lengths, then add only the first and last offsets. The checksum for this
variant is 51699902. The runner writes `endpoints.xl` and a matching C
control into the output directory. Compare the two compilers within the
same variant, since the amount of work differs across variants.

Use `--resize-only` to measure allocation, resizing and the length fold
without writing or reading individual elements. This variant generates
`resize_only.xl` and checks for 51691328 in all three lanes.

Use `--two-pass` to traverse the same table twice. Both xlang and C
replace the first offset with the low byte of the first sum, then add
three times each updated offset. The checksum 58246727 depends on both
passes and the intervening write. The runner generates `two_pass.xl`.

Use `--repeated` to give traversal more weight than shape export. After
the first sum, both programs repeat the rewrite and weighted sum 24
times. Each pass depends on the previous result. The expected checksum
is 171261503. Run `--two-pass` separately to measure a shorter workload.

The companion regression in `test/cases/cgen_xlir_array_index_loop.xl`
also covers `data[-1 - i]`, signed offsets crossing zero and limits
larger than the array. Its C host interrupts both polls and checks
that resuming or catching an error preserves the exact partial sum.
Run it through `test/suites/09_artifact_closure.bat` with the test
environment configured.

For a single JIT smoke test run
`release/win_x64/xl.exe run test/interop/array_extents/workload.xl`.

The full traversal and indexed modes export a 64-segment SVG path, build a table of
383 byte offsets, fold the remaining lengths into a rolling hash and sum
the table. The checksum is 53333249. The table processing is synthetic and
depends on the length of the export, not on the individual SVG characters.
Shape construction, closing, printing, compilation and process startup are
outside the clock interval. Each sample covers 24 paths by default.
Use `--paths 240` to time longer batches on a busy machine. The setting
applies to all three modes, both compiler builds and both C controls.

The three columns under `nsPerPath` in `summary.json` are nanoseconds per path.

1. Handwritten C calls the typed-array count getter on every iteration.
2. xlang uses `offsets.length` in the loop and then reads the selected offsets.
3. Handwritten C uses the validated count saved before the loop.

Use the third column to measure the remaining gap to cached C. Both controls
use the same XGE producer and XRT typed arrays. They abort on invalid results.
xlang also has managed array ownership, checked calls and cleanup polls.
The `xlangOverCachedC` field divides the xlang time by the cached C time
in the same rotation, then takes the median within each process and across
processes. For example, 1.20 means xlang took 20% longer. This paired
ratio can differ from dividing the two independent time medians.

For AOT and JIT, each result is the median of eight process medians with
three warmups and 13 samples per column. Each DLL host loads both builds,
alternates all six columns, then checks repeated retirement and unload.
The runner reverses load order across eight processes. Each host discards
three warmups and records 15 samples per column. Raw ticks are in the logs.

## Compiler cost of exceptional exits

Run this separately from the XGE benchmark. Use an xlang build from
`648da901c` as the unshared baseline, a build with the unwind optimization,
and a fresh output directory. Keep the same SDK and runtime for both.

```powershell
python test/interop/array_extents/unwind.py $before $after $out --core 4
```

The script generates 96 exported functions with alternating resize and
append loops, a write between two traversals, and 96 checked calls. It
runs both compilers, then expands every new jump to a previous unwind
in the same function. The expanded C must match the baseline line by
line. Unrelated compiler output changes require separate comparisons.

On Windows x64, `--core` also times compilation of the two C buffers
using one copy of TCC from the baseline compiler. Each pair alternates
order and uses fresh compiler states. The first two pairs warm up TCC.
`summary.json` contains the next 32 pairs and their median percentage
saving. The timer excludes XLIR generation, linking, and program execution.
Use `many_run.xl` for CLI builds and `sized.xl` for shared libraries.

## Isolating JIT cleanup poll placement

On Windows x64, set `$before` and `$after` to compiler directories as above.
Use the same TinyCC JIT and runtime in both. For the fallthrough change
compare `e5bc7728c` with `2b6ddd09a`. Choose available logical processors
and fresh output directories. Keep the generated workload and its siblings
together.

```powershell
python test/interop/array_extents/compare.py $before $after build/repeated --core 4 --paths 240 --repeated
python test/interop/array_extents/poll_layout.py $before $after build/repeated/repeated.xl build/layout --cores 4 6 8 10
python test/interop/array_extents/poll_layout.py $before $before build/repeated/repeated.xl build/control --cores 4 6 8 10
```

`poll_layout.py` extracts the weighted sum loop and cleanup macros from
each compiler's C output. It runs both versions in one baseline JIT
process with an empty cleanup queue. Each pair must have the same loop
address modulo 64. The test checks 16 distinct offsets and lengths 1
through 384. It depends on the current generated C structure.

After two warmups, each offset gets 16 paired thread cycle measurements
with alternating order. Each call processes 383 or 384 elements 1,300
times. In `summary.json`, positive `savingPct` means fewer cycles at that
offset. The last command estimates noise using identical compilers.
This isolates the loop from XGE and the rest of the generated function.
Use `compare.py` for end-to-end results and the array ABI gate for pending
callbacks and cleanup failures.

## Matching the JIT position of the handwritten control

When a change to generated C also moves the handwritten function in the
JIT image, both sides of the time ratio can change. Compare the raw times
first. To check sensitivity on Windows x64, repeat the full workload at
several common offsets for `extent_native`.

```powershell
foreach ($offset in 0,16,32,48) {
    python test/interop/array_extents/compare.py $before $after "build/jit-$offset" --core 6 --paths 240 --repeated --jit-control-offset $offset
}
```

This option runs only JIT. It pads the code before the C function and
checks the entry address modulo 64 in every process before accepting the
samples. The padding and address report are outside the timed region.
The generated xlang code is free to move. Compare before and after at
each offset and report the spread. Keep the ordinary runs as a separate
measure of the shipped layout.
