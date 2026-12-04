#!/usr/bin/env bash
set -euo pipefail

# C sanitizer、Python 标准 bz2 互通与 XLang JIT/AOT。
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
cd "$root"
export XLANG_PACKAGE_PATH="$root/release/linux_x64/extlibs"
work=${BZ2_TEST_WORK:-"$root/build/test/bz2_linux_guard"}
mkdir -p "$work"
cc=${CC:-gcc}
pkg=release/linux_x64/extlibs/bz2
vendor=release/linux_x64/extlibs/_bzip2/third_party/bzip2
includes=(-Ilib/xrt -Ilib/xruntime)
if [[ -n ${XRT_INCLUDE:-} ]]; then includes=("-I$XRT_INCLUDE"); fi
input_paths() {
    printf '%s\0' tools/check_extlib_native_globals.ps1 tools/check_extlib_native_globals.sh
    find "$pkg" release/linux_x64/extlibs/_bzip2 -type f -print0
    printf '%s\0' lib/xrt/xrt.h lib/xruntime/xruntime.h test/support/extlib_codec_runtime.c \
        test/support/extlib_codec_file_rollback.h test/support/extlib_codec_reader_budget.h \
        tools/check_extlib_bz2.sh tools/check_extlib_bz2_interop.py release/linux_x64/xl \
        release/linux_x64/libxl.so release/linux_x64/libxlc.so release/linux_x64/include/xrt_decl.h \
        release/linux_x64/include/xruntime_decl.h release/linux_x64/include/xl_extlib_abi.h \
        test/cases/extlib_bz2.xl test/cases/extlib_bz2_progress.xl \
        release/linux_x64/examples/extlibs/compression/bz2.xl release/linux_x64/examples/extlibs/compression/bz2_basic.xl \
        release/linux_x64/examples/extlibs/compression/bz2_files.xl \
        release/linux_x64/examples/extlibs/compression/bz2_basic.expected.txt release/linux_x64/examples/extlibs/compression/bz2_files.expected.txt
    if [[ -n ${XRT_INCLUDE:-} ]]; then printf '%s\0' "$XRT_INCLUDE/xrt.h" "$XRT_INCLUDE/xruntime.h"; fi
}
mapfile -d '' inputs < <(input_paths | sort -zu)
sanitize=(-fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie -no-pie -pthread)
flags=(-std=c11 -D_GNU_SOURCE -O1 -g -Wall -Wextra -Werror "${includes[@]}" "${sanitize[@]}")
export ASAN_OPTIONS=detect_leaks=1:halt_on_error=1
export UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1

# 只规范化黄金文件的 CRLF 行尾，实际输出仍逐字比较，不能吞正文差异。
golden_output() {
    diff -u <(sed 's/\r$//' "$1") "$2"
}
sha256sum "${inputs[@]}" > "$work/inputs.before.sha256"
# 失败也记录退出码和输入漂移，不能复用上一次通过留下的验收结论。
finish_gate() {
    result=$?
    trap - EXIT
    set +e
    mapfile -d '' after < <(input_paths | sort -zu)
    sha256sum "${after[@]}" > "$work/inputs.after.sha256"
    if ! diff -u "$work/inputs.before.sha256" "$work/inputs.after.sha256"; then result=125; fi
    printf '%s\n' "$result" > "$work/exit-code.txt"
    if [[ $result == 0 ]]; then printf 'BZ2 Linux C ASan/UBSan, XLang JIT/AOT and parity gate: PASS\n'; fi
    exit "$result"
}
trap finish_gate EXIT
for kind in compressor decompressor; do
    case="private_${kind}_negative"
    if timeout 90s ./release/linux_x64/xl check "$pkg/test/$case.xl" > "$work/$case.txt" 2>&1; then
        printf 'bz2: %s must be rejected\n' "$case" >&2
        exit 1
    fi
    if ! grep -Fq 'updateNative' "$work/$case.txt" ||
       ! grep -Fq 'access' "$work/$case.txt"; then
        cat "$work/$case.txt" >&2
        printf 'bz2: expected private-access diagnostic\n' >&2
        exit 1
    fi
done
"$cc" --version > "$work/compiler.txt"
for order in ALONE CORE_FIRST NATIVE_FIRST XRT_FIRST; do
    "$cc" "${flags[@]}" "-DBZ2_$order" -fsyntax-only "$pkg/test/native_header.c"
done
"$cc" "${flags[@]}" -DXRT_MODULE_DIR -DXRT_MODULE_DIR_TEMP -DXRT_MODULE_FILE_WHOLE -DXRT_MODULE_PATH \
    -c test/support/extlib_codec_runtime.c -o "$work/runtime.o"
objects=("$work/runtime.o")
for source in xrt_bz2 xrt_bz2_file bz2_native; do
    "$cc" "${flags[@]}" -c "$pkg/$source.c" -o "$work/$source.o"
    objects+=("$work/$source.o")
done
for source in blocksort huffman crctable randtable compress decompress bzlib; do
    "$cc" -std=c11 -D_GNU_SOURCE -O1 -g "${sanitize[@]}" -c "$vendor/$source.c" -o "$work/vendor-$source.o"
    objects+=("$work/vendor-$source.o")
done
for name in test_bz2 test_bz2_boundaries test_bz2_stream test_bz2_alloc; do
    "$cc" "${flags[@]}" -DNDEBUG "$pkg/test/$name.c" "${objects[@]}" -lm -ldl -o "$work/$name"
    timeout 60s "$work/$name" 2>&1 | tee "$work/$name.log"
done
cargs=("$pkg/xrt_bz2.c" "$vendor"/{blocksort,huffman,crctable,randtable,compress,decompress,bzlib}.c)
timeout 90s ./release/linux_x64/xl run "$pkg/test/test_bz2_stream.c" "${cargs[@]}" \
    --inc-path lib/xrt > "$work/stream.jit.log"
timeout 180s ./release/linux_x64/xl build "$pkg/test/test_bz2_stream.c" "${cargs[@]}" \
    --inc-path lib/xrt -o "$work/stream-aot"
timeout 90s "$work/stream-aot" > "$work/stream.aot.log"
diff -u "$work/test_bz2_stream.log" "$work/stream.jit.log"
diff -u "$work/test_bz2_stream.log" "$work/stream.aot.log"
"$cc" "${flags[@]}" "$pkg/test/bz2_interop.c" "${objects[@]}" -lm -ldl -o "$work/interop"
python3 tools/check_extlib_bz2_interop.py "$work/interop" "$work/interop-files" | tee "$work/interop.log"
for name in basic files; do
    "$cc" "${flags[@]}" "$pkg/examples/$name.c" "${objects[@]}" -lm -ldl -o "$work/$name"
    timeout 30s "$work/$name" > "$work/$name.log"
    golden_output "release/linux_x64/examples/extlibs/compression/bz2_$name.expected.txt" "$work/$name.log"
    timeout 30s ./release/linux_x64/xl run "$pkg/examples/$name.c" > "$work/$name-direct.log"
    diff -u "$work/$name.log" "$work/$name-direct.log"
done
timeout 30s ./release/linux_x64/xl run release/linux_x64/examples/extlibs/compression/bz2_c.c > "$work/central-direct.log"
printf 'bz2 C example: PASS\n' > "$work/central-expected.log"
diff -u "$work/central-expected.log" "$work/central-direct.log"
"$cc" "${flags[@]}" -DNDEBUG "$pkg/test/test_bz2_files.c" "${objects[@]}" -lm -ldl -o "$work/test_bz2_files"
timeout 90s "$work/test_bz2_files" "$work/files-$$" 2>&1 | tee "$work/test_bz2_files.log"
"$cc" "${flags[@]}" "$pkg/test/test_bz2_cleanup.c" "${objects[@]}" -lm -ldl -o "$work/cleanup"
timeout 90s "$work/cleanup" "$work/cleanup-files" 2>&1 | tee "$work/cleanup.log"
timeout 90s ./release/linux_x64/xl run "$pkg/test/test_bz2_cleanup.c" -- "$work/cleanup-jit"
timeout 180s ./release/linux_x64/xl build "$pkg/test/test_bz2_cleanup.c" -o "$work/cleanup-aot"
timeout 90s "$work/cleanup-aot" "$work/cleanup-aot-files"
printf '[bz2] XLang file JIT gate\n'
timeout 180s ./release/linux_x64/xl run "$pkg/test/file_ops.xl"
timeout 90s ./release/linux_x64/xl run "$pkg/test/text_transfer.xl"
timeout 90s ./release/linux_x64/xl run release/linux_x64/examples/extlibs/compression/bz2_basic.xl > "$work/basic_xl.log"
golden_output release/linux_x64/examples/extlibs/compression/bz2_basic.expected.txt "$work/basic_xl.log"
diff -u "$work/basic.log" "$work/basic_xl.log"
timeout 90s ./release/linux_x64/xl run release/linux_x64/examples/extlibs/compression/bz2_files.xl > "$work/files_xl.log"
golden_output release/linux_x64/examples/extlibs/compression/bz2_files.expected.txt "$work/files_xl.log"
diff -u "$work/files.log" "$work/files_xl.log"
printf '[bz2] XLang JIT/AOT gate\n'
timeout 90s ./release/linux_x64/xl run test/cases/extlib_bz2.xl
timeout 90s ./release/linux_x64/xl run test/cases/extlib_bz2_progress.xl
timeout 90s ./release/linux_x64/xl run release/linux_x64/examples/extlibs/compression/bz2.xl > "$work/example-xl-full.log"
for name in central progress file_ops text_transfer; do
    printf '[bz2] AOT %s\n' "$name"
    case "$name" in
        central) source=test/cases/extlib_bz2.xl ;;
        progress) source=test/cases/extlib_bz2_progress.xl ;;
        file_ops) source="$pkg/test/file_ops.xl" ;;
        text_transfer) source="$pkg/test/text_transfer.xl" ;;
    esac
    timeout 180s ./release/linux_x64/xl build "$source" -o "$work/bz2-$name-aot"
    timeout 90s "$work/bz2-$name-aot"
done

# 默认保留关闭态回滚的16组双故障验收。
"$cc" "${flags[@]}" "$pkg/test/test_bz2_commit_cleanup.c" "${objects[@]}" -lm -ldl -o "$work/commit-cleanup"
commit_status=0
timeout 90s "$work/commit-cleanup" "$work/commit-cleanup-files" 2>&1 | tee "$work/commit-cleanup.log" || commit_status=$?
for name in full basic files; do
    printf '[bz2] AOT example %s\n' "$name"
    source=release/linux_x64/examples/extlibs/compression/bz2.xl
    if [[ $name != full ]]; then source="release/linux_x64/examples/extlibs/compression/bz2_$name.xl"; fi
    timeout 180s ./release/linux_x64/xl build "$source" -o "$work/bz2-$name-aot"
    timeout 90s "$work/bz2-$name-aot" > "$work/example-xl-$name-aot.log"
    if [[ $name == full ]]; then
        diff -u "$work/example-xl-full.log" "$work/example-xl-full-aot.log"
    else
        diff -u "$work/${name}_xl.log" "$work/example-xl-$name-aot.log"
        diff -u "$work/$name.log" "$work/example-xl-$name-aot.log"
    fi
done
printf 'commit-cleanup\t%d\n' "$commit_status" > "$work/boundaries.tsv"
fixture="$pkg/test/top_level.xl"
printf 'bz2 top-level: PASS\n' > "$work/top-level.expected"
status=0
{
    timeout 90s ./release/linux_x64/xl run "$fixture" > "$work/top-level.jit" &&
    cmp "$work/top-level.expected" "$work/top-level.jit" &&
    timeout 180s ./release/linux_x64/xl build "$fixture" -o "$work/top-level" &&
    timeout 90s "$work/top-level" > "$work/top-level.aot" &&
    cmp "$work/top-level.expected" "$work/top-level.aot"
} 2> "$work/top-level.stderr" || status=$?
printf 'top-level\t%d\n' "$status" >> "$work/boundaries.tsv"
if ((status != 0)); then cat "$work/top-level.stderr" >&2; fi
if ((commit_status != 0 || status != 0)); then exit 1; fi
