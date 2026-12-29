#!/usr/bin/env bash
set -euo pipefail

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
cd "$root"
packages=("$@")
if ((${#packages[@]} == 0)); then packages=(lz4 bz2 lzma miniz snappy xxhash zstd gzip dotenv progress roaring trie); fi
for package in "${packages[@]}"; do
    case "$package" in
        lz4|bz2|lzma|miniz|snappy|xxhash|zstd|gzip|dotenv|progress|roaring|trie) ;;
        *) printf 'unsupported native global fixture: %s\n' "$package" >&2; exit 2 ;;
    esac
done
source "$root/tools/extlib_codec_workspace.sh"
export XLANG_PACKAGE_PATH="$root/release/linux_x64/extlibs"

input_paths() {
    for package in "${packages[@]}"; do
        find "release/linux_x64/extlibs/$package" -type f -print0
        if [[ $package == bz2 ]]; then find release/linux_x64/extlibs/_bzip2 -type f -print0; fi
    done
    printf '%s\0' lib/xrt/xrt.h lib/xruntime/xruntime.h release/linux_x64/xl release/linux_x64/libxl.so \
        release/linux_x64/libxlc.so tools/check_extlib_native_globals.ps1 tools/check_extlib_native_globals.sh tools/extlib_codec_workspace.sh
    find release/linux_x64/include -type f -print0
}

codec_gate_begin native-globals "" 'Native global lifetime JIT/AOT checks: PASS'
printf '%s\n' "XLANG_PACKAGE_PATH=$XLANG_PACKAGE_PATH" > "$work/environment.txt"
printf 'phase\texit\n' > "$work/results.tsv"

# 每个失败都保留原始退出码；不因首个包失败而漏掉其余包。
run() {
    local name=$1 seconds=$2
    shift 2
    printf '%q ' timeout "${seconds}s" "$@" > "$work/$name.command"
    printf '\n' >> "$work/$name.command"
    last_status=0
    timeout "${seconds}s" "$@" > "$work/$name.stdout" 2> "$work/$name.stderr" || last_status=$?
    printf '%s\t%s\n' "$name" "$last_status" >> "$work/results.tsv"
    printf '[native-globals] %s: exit=%s\n' "$name" "$last_status"
    cat "$work/$name.stdout" "$work/$name.stderr"
}

failed=0
for package in "${packages[@]}"; do
    printf '%s top-level: PASS\n' "$package" > "$work/$package.expected"
    fixtures=(top_level)
    case "$package" in progress|roaring|trie) fixtures+=(local_top_level_control) ;; esac
    for fixture in "${fixtures[@]}"; do
        source="release/linux_x64/extlibs/$package/test/$fixture.xl"
        label=$package
        if [[ $fixture != top_level ]]; then label="$package-local"; fi
        run "$label-jit" 90 ./release/linux_x64/xl run "$source"
        if ((last_status != 0)) || ! cmp -s "$work/$package.expected" "$work/$label-jit.stdout"; then failed=1; fi
        run "$label-build" 180 ./release/linux_x64/xl build "$source" -o "$work/$label"
        if ((last_status != 0)); then failed=1; continue; fi
        run "$label-aot" 90 "$work/$label"
        if ((last_status != 0)) || ! cmp -s "$work/$package.expected" "$work/$label-aot.stdout"; then failed=1; fi
    done
done
completed=1
exit "$failed"
