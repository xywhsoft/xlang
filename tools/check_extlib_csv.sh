#!/usr/bin/env bash
set -euo pipefail
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
cd "$root"
if [[ -n "${CSV_WORK_DIR:-}" ]]; then
    work=${CSV_WORK_DIR%/}
    [[ $work = /* ]] || work=$root/$work
    [[ ! -e $work.report.txt && ! -L $work.report.txt ]] || { printf 'CSV report exists: %s\n' "$work.report.txt" >&2; exit 2; }
    mkdir -- "$work"
else
    work=$(mktemp -d "${TMPDIR:-/tmp}/xlang-csv-XXXXXX")
    [[ $work = /* ]] || work=$root/$work
fi
readonly work
phase=setup
snapshot=false
cleanup() {
    local result=$? changed=unknown
    trap - EXIT
    set +e
    if $snapshot; then
        sha256sum "${inputs[@]}" > "$work/inputs.after.sha256" &&
            diff -u "$work/inputs.before.sha256" "$work/inputs.after.sha256" > "$work/input-changes.txt"
        changed=$?
        if ((changed != 0 && result == 0)); then result=1; fi
    fi
    if ! (set -C
        {
            printf 'exit=%s\nphase=%s\nchanged-inputs=%s\n' "$result" "$phase" "$changed"
            if [[ -f $work/phases.tsv ]]; then cat "$work/phases.tsv"; fi
        } > "$work.report.txt"
    ); then result=1; fi
    printf '[csv] phase=%s exit=%s report=%s\n' "$phase" "$result" "$work.report.txt" >&2
    rm -rf -- "$work" || result=$?
    exit "$result"
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
trap 'exit 129' HUP
export TMPDIR="$work"
pkg=release/linux_x64/extlibs/csv
cc=${CC:-gcc}
xl=release/linux_x64/xl
failures=0
mapfile -d '' inputs < <(
    { find "$pkg" release/linux_x64/include -type f -print0
      printf '%s\0' lib/xrt/xrt.h lib/xruntime/xruntime.h test/support/extlib_csv_runtime.c \
          tools/check_extlib_csv.sh tools/check_extlib_csv_interop.py tools/check_extlib_csv_abi.py release/linux_x64/xl release/linux_x64/libxl.so release/linux_x64/libxlc.so \
          test/cases/extlib_csv.xl release/linux_x64/examples/extlibs/data_format/csv.xl \
          release/linux_x64/examples/extlibs/data_format/csv_basic.xl release/linux_x64/examples/extlibs/data_format/csv_files.xl \
          release/linux_x64/examples/extlibs/data_format/csv_basic.expected.txt release/linux_x64/examples/extlibs/data_format/csv_files.expected.txt
      compiler=$(command -v "$cc" || true)
      if [[ -f "$compiler" ]]; then printf '%s\0' "$compiler"; fi
      if [[ -n ${CSV_DECLARATIONS:-} ]]; then printf '%s\0' "$CSV_DECLARATIONS"; fi
    } | sort -zu
)
sha256sum "${inputs[@]}" > "$work/inputs.before.sha256"
snapshot=true
run() {
    phase=$1
    local seconds=$2 result=0
    shift 2
    printf '[csv] %s\n' "$phase"
    printf '%q ' "$@" > "$work/$phase.command"
    printf '\n' >> "$work/$phase.command"
    timeout "${seconds}s" "$@" > "$work/$phase.stdout" 2> "$work/$phase.stderr" || result=$?
    printf '%s\n' "$result" > "$work/$phase.exit"
    printf '%s\t%s\n' "$phase" "$result" >> "$work/phases.tsv"
    cat "$work/$phase.stdout"
    cat "$work/$phase.stderr" >&2
    return "$result"
}
observe() {
    if run "$@"; then :; else failures=$((failures + 1)); fi
}
golden() {
    # 只统一行尾，正文中的独立 CR 仍参与精确比较。
    sed 's/\r$//' "$1" > "$work/expected.txt"
    diff -u "$work/expected.txt" "$2"
}
build_run() {
    if run "$1-build" 120 "$xl" build "$2" -o "$work/$1"; then
        observe "$1-run" 45 "$work/$1"
    else failures=$((failures + 1)); fi
}
flags=(-std=c11 -D_GNU_SOURCE -O1 -g -Wall -Wextra -Werror -Ilib/xrt -I"$pkg/include"
       -fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie -no-pie -pthread)
export ASAN_OPTIONS=detect_leaks=1:halt_on_error=1
export UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1
run compiler-info 120 "$cc" --version
run runtime-compile 120 "$cc" "${flags[@]}" -DXRT_MODULE_THREAD -DXRT_MODULE_ATOMIC -c test/support/extlib_csv_runtime.c -o "$work/runtime.o"
objects=("$work/runtime.o")
mapfile -t sources < <(python3 -c 'import json; print("\n".join(json.load(open("release/linux_x64/extlibs/csv/xlang.package.json"))["artifact"]["cSources"]))')
for source in "${sources[@]}"; do
    object="$work/${source%.c}.o"
    run "${source%.c}-compile" 120 "$cc" "${flags[@]}" -Wmissing-prototypes -c "$pkg/$source" -o "$object"
    objects+=("$object")
done
for name in test_csv test_csv_boundary test_csv_stream test_csv_error_cause test_csv_alloc test_csv_files test_csv_contracts test_csv_threads test_csv_bom_values; do
    run "$name-compile" 120 "$cc" "${flags[@]}" "$pkg/test/$name.c" "${objects[@]}" -lm -ldl -o "$work/$name"
    run "$name-run" 90 "$work/$name"
done
run bom-independent-gcc 150 python3 "$pkg/test/check_bom_records.py" --driver "$work/test_csv_bom_values" --records-out "$work/bom-gcc.tsv"
run bom-direct-c 120 "$xl" run "$pkg/test/test_csv_bom_values.c"
run bom-independent-tcc 150 python3 "$pkg/test/check_bom_records.py" --xl "$xl" --source "$pkg/test/test_csv_bom_values.c" --records-out "$work/bom-tcc.tsv"
run bom-c-aot-build 180 "$xl" build "$pkg/test/test_csv_bom_values.c" -o "$work/bom-c-aot"
run bom-c-aot 120 "$work/bom-c-aot"
run bom-independent-aot 150 python3 "$pkg/test/check_bom_records.py" --driver "$work/bom-c-aot" --records-out "$work/bom-aot.tsv"
run interop-compile 120 "$cc" "${flags[@]}" "$pkg/test/csv_interop.c" "${objects[@]}" -lm -ldl -o "$work/interop"
run python-interop 180 python3 tools/check_extlib_csv_interop.py "$work/interop" "$work/interop-data"
run closed-rollback-compile 120 "$cc" "${flags[@]}" "$pkg/test/file_rollback_closed.c" "${objects[@]}" -lm -ldl -o "$work/file_rollback_closed"
observe closed-rollback 90 "$work/file_rollback_closed" "$work"

# 原始语言正例分别执行；某项失败不掩盖后续独立边界，最终仍返回非零。
for name in central full boundaries files aot_core global_lifecycle bom_values; do
    source="$pkg/test/$name.xl"
    [[ $name != central ]] || source=test/cases/extlib_csv.xl
    [[ $name != full ]] || source=release/linux_x64/examples/extlibs/data_format/csv.xl
    observe "$name-jit" 90 "$xl" run "$source"
    build_run "$name-aot" "$source"
    run "$name-cgen" 90 "$xl" cgen "$source" --emit "$work/module-$name.c"
done
run collect-abi 90 python3 tools/check_extlib_csv_abi.py "$pkg/src/csv.xl" "$work/abi.c" "$work"/module-*.c
run generated-abi 120 "$cc" "${flags[@]}" -fsyntax-only "$work/abi.c"
for name in native constructor; do
    status=0
    run "private-$name" 90 "$xl" check "$pkg/test/private_$name.xl" || status=$?
    cat "$work/private-$name.stdout" "$work/private-$name.stderr" > "$work/private-$name.txt"
    if [[ $status != 1 ]] || ! grep -Fq access "$work/private-$name.txt"; then
        failures=$((failures + 1))
    elif [[ $name == native ]]; then grep -Fq fieldNative "$work/private-$name.txt"; fi
done
for name in basic files streaming bom_values; do
    c_source="$pkg/examples/$name.c"
    xl_source="release/linux_x64/examples/extlibs/data_format/csv_$name.xl"
    expected="release/linux_x64/examples/extlibs/data_format/csv_$name.expected.txt"
    if [[ $name == streaming || $name == bom_values ]]; then
        c_source="$pkg/examples/${name}_c.c"
        xl_source="$pkg/examples/$name.xl"
        expected="$pkg/examples/$name.expected.txt"
    fi
    run "$name-c-compile" 120 "$cc" "${flags[@]}" "$c_source" "$work/runtime.o" -lm -ldl -o "$work/$name"
    run "$name-c-run" 90 "$work/$name"
    golden "$expected" "$work/$name-c-run.stdout"
    run "$name-c-direct" 90 "$xl" run "$c_source"
    golden "$expected" "$work/$name-c-direct.stdout"
    build_run "$name-c-aot" "$c_source"
    if [[ -f $work/$name-c-aot-run.stdout ]]; then golden "$expected" "$work/$name-c-aot-run.stdout"; fi
    observe "$name-jit" 90 "$xl" run "$xl_source"
    build_run "$name-xl-aot" "$xl_source"
    # 错误退出已经记录；有完整输出但退出失败时，仍不能当成成功。
    if [[ $(< "$work/$name-jit.exit") == 0 ]]; then golden "$expected" "$work/$name-jit.stdout"; fi
    if [[ -f $work/$name-xl-aot-run.exit ]] && [[ $(< "$work/$name-xl-aot-run.exit") == 0 ]]; then
        golden "$expected" "$work/$name-xl-aot-run.stdout"
    fi
done
if [[ -n ${CSV_DECLARATIONS:-} ]]; then run supplied-abi 120 "$cc" "${flags[@]}" -fsyntax-only "$CSV_DECLARATIONS"; fi
phase=language-summary
if ((failures)); then printf 'CSV language boundary failures: %s\n' "$failures" >&2; exit 1; fi
printf 'CSV Linux C ASan/UBSan and XLang parity gate: PASS\n'
