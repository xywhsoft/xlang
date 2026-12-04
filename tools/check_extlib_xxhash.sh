#!/usr/bin/env bash
set -euo pipefail
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
cd "$root"
work=$(mktemp -d "${TMPDIR:-/tmp}/xlang-xxhash-XXXXXX")
cleanup() {
    result=$?
    trap - EXIT
    set +e
    mapfile -d '' after < <(input_paths | sort -z)
    sha256sum "${after[@]}" > "$work/inputs.after.sha256"
    if ! diff -u "$work/inputs.before.sha256" "$work/inputs.after.sha256"; then result=125; fi
    if ((result == 0 && completed == 0)); then result=125; fi
    if ((result == 0)); then rm -rf -- "$work"
    else printf '[xxhash] FAIL exit=%s artifacts=%s\n' "$result" "$work" >&2; fi
    exit "$result"
}
completed=0
trap cleanup EXIT
trap 'exit 129' HUP
trap 'exit 130' INT
trap 'exit 143' TERM
cc=${CC:-gcc}
pkg=release/linux_x64/extlibs/xxhash
cc_path=$(command -v "$cc")
cc1_path=$("$cc" -print-prog-name=cc1)
input_paths() {
    find "$pkg" release/linux_x64/include -type f -print0
    printf '%s\0' .gitattributes lib/xrt/xrt.h lib/xruntime/xruntime.h \
        test/support/extlib_codec_runtime.c test/support/extlib_hash_reader_contract.h tools/check_extlib_xxhash.sh \
        tools/check_extlib_native_globals.ps1 tools/check_extlib_native_globals.sh \
        release/linux_x64/xl release/linux_x64/libxl.so release/linux_x64/libxlc.so "$cc_path" "$cc1_path" test/cases/extlib_xxhash.xl \
        test/cases/extlib_xxhash_boundaries.xl \
        test/cases/extlib_xxhash_progress.xl \
        release/linux_x64/examples/extlibs/algo/xxhash.xl \
        release/linux_x64/examples/extlibs/algo/xxhash_basic.xl \
        release/linux_x64/examples/extlibs/algo/xxhash_basic.expected.txt
}
mapfile -d '' inputs < <(input_paths | sort -z)
flags=(-std=c11 -D_GNU_SOURCE -O1 -g -Wall -Wextra -Werror -Ilib/xrt -Ilib/xruntime
       -fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie -no-pie -pthread)
export ASAN_OPTIONS=detect_leaks=1:halt_on_error=1
export UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1
sha256sum "${inputs[@]}" > "$work/inputs.before.sha256"
"$cc" --version > "$work/compiler.txt"
"$cc" "${flags[@]}" -DXRT_MODULE_THREAD -c test/support/extlib_codec_runtime.c -o "$work/runtime.o"
timeout 120s "$cc" "${flags[@]}" "$pkg/test/reader_contract_c.c" "$work/runtime.o" -lm -ldl -o "$work/reader-contract"
timeout 60s "$work/reader-contract" | tee "$work/reader-contract.log"
grep -Eq '^xxhash reader contract: 1 variants, 448 cases, [0-9]+ checks, 436 guarded failures, 4 real OOM, 0 failures$' "$work/reader-contract.log"
grep -Fxq 'xxhash Reader budget: 42 cases, 0 failures' "$work/reader-contract.log"
objects=()
for source in xrt_xxhash.c xxhash_native.c third_party/xxhash.c; do
    object="$work/native-${#objects[@]}.o"
    "$cc" "${flags[@]}" -c "$pkg/$source" -o "$object"
    objects+=("$object")
done
for name in test_xxhash test_xxhash_native; do
    selected=("${objects[@]}")
    if [[ "$name" == test_xxhash ]]; then selected=("${objects[2]}"); fi
    "$cc" "${flags[@]}" -DNDEBUG "$pkg/test/$name.c" "${selected[@]}" "$work/runtime.o" -lm -ldl -o "$work/$name"
    args=()
    if [[ $name == test_xxhash_native ]]; then args+=("$pkg/test/vectors.json"); fi
    timeout 60s "$work/$name" "${args[@]}" 2>&1 | tee "$work/$name.log"
done
"$cc" "${flags[@]}" "$pkg/test/reader_preflight_c.c" "${objects[@]}" "$work/runtime.o" -lm -ldl -o "$work/reader-preflight"
printf 'xxhash Reader preflight: 9 cases, 0 failures\n' > "$work/preflight.expected.txt"
timeout 60s "$work/reader-preflight" | tee "$work/preflight.gcc.txt"
diff -u "$work/preflight.expected.txt" "$work/preflight.gcc.txt"
timeout 90s ./release/linux_x64/xl run "$pkg/test/reader_preflight_c.c" | tee "$work/preflight.jit.txt"
diff -u "$work/preflight.expected.txt" "$work/preflight.jit.txt"
timeout 180s ./release/linux_x64/xl build "$pkg/test/reader_preflight_c.c" -o "$work/preflight.aot"
timeout 90s "$work/preflight.aot" | tee "$work/preflight.aot.txt"
diff -u "$work/preflight.expected.txt" "$work/preflight.aot.txt"
"$cc" "${flags[@]}" -DNDEBUG "$pkg/examples/basic.c" "${objects[@]}" "$work/runtime.o" -lm -ldl -o "$work/basic"
timeout 30s "$work/basic" > "$work/basic.log"
sed 's/\r$//' release/linux_x64/examples/extlibs/algo/xxhash_basic.expected.txt > "$work/basic.expected.txt"
diff -u "$work/basic.expected.txt" "$work/basic.log"
# 本脚本在平台对应的发布树运行；隔离快照由调用方提供。
timeout 90s ./release/linux_x64/xl run "$pkg/examples/basic.c" > "$work/basic_direct.log"
diff -u "$work/basic.log" "$work/basic_direct.log"
for pair in private_update_negative:updateNative private_string_length_negative:updateStrNative; do
    name=${pair%%:*}
    method=${pair#*:}
    if timeout 30s ./release/linux_x64/xl check "$pkg/test/$name.xl" > "$work/$name.log" 2>&1; then
        printf 'xxhash private member escaped its class: %s\n' "$name" >&2
        exit 1
    fi
    grep -Fq 'access' "$work/$name.log"
    grep -Fq "$method" "$work/$name.log"
done
for name in invalid_seed_negative invalid_seed32_overflow; do
    if timeout 30s ./release/linux_x64/xl check "$pkg/test/$name.xl" > "$work/$name.log" 2>&1; then
        printf 'xxhash invalid seed accepted: %s\n' "$name" >&2
        exit 1
    fi
    grep -Fq '[sem]' "$work/$name.log"
done
for name in extlib_xxhash extlib_xxhash_boundaries extlib_xxhash_progress; do
    timeout 90s ./release/linux_x64/xl run "test/cases/$name.xl"
done
for name in seeded_boundaries stream_limit xxh3 ownership; do
    timeout 90s ./release/linux_x64/xl run "$pkg/test/$name.xl"
done
timeout 90s ./release/linux_x64/xl cgen "$pkg/test/ownership.xl" --emit "$work/ownership.c"
for symbol in xxxhash_hash64_hex xxxhash_hash64_str_hex xxxhash_hash32_hex \
    xxxhash_hash32_str_hex xxxhash_hash3_64_hex xxxhash_hash3_64_str_hex \
    xxxhash_hash3_128_hex xxxhash_hash3_128_str_hex xxxhash_file64_hex \
    xxxhash_hasher_digest_hex; do
    if ! grep -Eq "v[0-9]+\\.Data[[:space:]]*=[[:space:]]*$symbol[[:space:]]*\\(" "$work/ownership.c"; then
        printf 'xxhash: %s must transfer its native string without a copy\n' "$symbol" >&2
        exit 1
    fi
done
timeout 90s ./release/linux_x64/xl run release/linux_x64/examples/extlibs/algo/xxhash.xl > "$work/full_jit.log"
test "$(tail -n 1 "$work/full_jit.log")" = 'xxhash example: PASS'
timeout 90s ./release/linux_x64/xl run release/linux_x64/examples/extlibs/algo/xxhash_basic.xl > "$work/basic_jit.log"
diff -u "$work/basic.log" "$work/basic_jit.log"
printf '[xxhash] XLang AOT gate\n'
for name in extlib_xxhash extlib_xxhash_boundaries extlib_xxhash_progress seeded_boundaries stream_limit xxh3 ownership xxhash xxhash_basic; do
    printf '[xxhash] AOT %s\n' "$name"
    case "$name" in
        extlib_*) source="test/cases/$name.xl" ;;
        seeded_boundaries|stream_limit|xxh3|ownership) source="$pkg/test/$name.xl" ;;
        *) source="release/linux_x64/examples/extlibs/algo/$name.xl" ;;
    esac
    timeout 180s ./release/linux_x64/xl build "$source" -o "$work/$name"
    timeout 90s "$work/$name" > "$work/${name}_aot.log"
done
diff -u "$work/basic.log" "$work/xxhash_basic_aot.log"
diff -u "$work/full_jit.log" "$work/xxhash_aot.log"
timeout 90s ./release/linux_x64/xl run "$pkg/test/reader_contract_c.c" > "$work/reader-contract.jit.txt"
timeout 180s ./release/linux_x64/xl build "$pkg/test/reader_contract_c.c" -o "$work/reader-contract.aot"
timeout 90s "$work/reader-contract.aot" > "$work/reader-contract.aot.txt"
diff -u "$work/reader-contract.log" "$work/reader-contract.jit.txt"
diff -u "$work/reader-contract.log" "$work/reader-contract.aot.txt"
printf '[xxhash] ordinary C/XLang JIT/AOT gate: PASS\n'
status=0
{
    timeout 90s ./release/linux_x64/xl run "$pkg/test/top_level.xl" > "$work/lifecycle.jit.txt" &&
    cmp <(printf 'xxhash top-level: PASS\n') "$work/lifecycle.jit.txt" &&
    timeout 180s ./release/linux_x64/xl build "$pkg/test/top_level.xl" -o "$work/lifecycle.aot" &&
    timeout 90s "$work/lifecycle.aot" > "$work/lifecycle.aot.txt" &&
    cmp <(printf 'xxhash top-level: PASS\n') "$work/lifecycle.aot.txt"
} > "$work/lifecycle.txt" 2>&1 || status=$?
printf '%s\n' "$status" > "$work/lifecycle.status"
if ((status != 0)); then cat "$work/lifecycle.txt" >&2; exit "$status"; fi
completed=1
printf 'xxhash Linux C ASan/UBSan, XLang JIT/AOT and parity gate: PASS\n'
