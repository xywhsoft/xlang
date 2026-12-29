#!/usr/bin/env bash
# Shared by compression and native lifetime tests. Keep the short report outside the workspace.
codec_gate_exit() {
    local result=$? changed=unknown
    trap - EXIT ERR HUP INT TERM
    set +e
    if ! cd -- "$root"; then
        result=125
    elif ((codec_snapshot)); then
        codec_gate_snapshot > "$work/inputs.after.sha256" &&
            diff -u "$work/inputs.before.sha256" "$work/inputs.after.sha256"
        changed=$?
        if ((changed)); then result=125; fi
    fi
    if ((result == 0 && !completed)); then result=125; fi
    if ! (set -C
        {
            printf 'exit=%s\nchanged-inputs=%s\n' "$result" "$changed"
            for file in boundaries.tsv boundary-status.tsv results.tsv failure.txt; do
                if [[ -s $work/$file ]]; then cat "$work/$file"; fi
            done
        } > "$work.report.txt"
    ); then result=125; fi
    if [[ -d $work && ! -L $work && -f $work/.owned-$$ ]]; then
        rm -rf -- "$work" || result=125
    else
        printf 'Unexpected test directory: %s\n' "$work" >&2
        result=125
    fi
    printf '[%s] exit=%s report=%s\n' "$codec_name" "$result" "$work.report.txt" >&2
    if ((result == 0)); then printf '%s\n' "$codec_success"; fi
    exit "$result"
}

codec_gate_snapshot() {
    input_paths | sort -zu | xargs -0 -r sha256sum --
}

codec_gate_begin() {
    local requested=$2 parent
    codec_name=$1
    codec_success=$3
    codec_snapshot=0
    completed=0
    if [[ -n $requested ]]; then
        requested=${requested%/}
        parent=$(cd -P -- "$(dirname -- "$requested")" && pwd)
        work=$parent/$(basename -- "$requested")
        if [[ -e $work.report.txt || -L $work.report.txt ]]; then
            printf 'Codec report already exists: %s\n' "$work.report.txt" >&2
            exit 2
        fi
        (umask 077; mkdir -- "$work") || exit 1
    else
        parent=$(cd -P -- "${TMPDIR:-/tmp}" && pwd)
        work=$(mktemp -d "$parent/xlang-$codec_name-XXXXXX") || exit 1
    fi
    readonly work
    if ! : > "$work/.owned-$$"; then rmdir -- "$work"; exit 125; fi
    trap codec_gate_exit EXIT
    trap 'exit 129' HUP
    trap 'exit 130' INT
    trap 'exit 143' TERM
    export TMPDIR="$work" TEMP="$work" TMP="$work"
    codec_gate_snapshot > "$work/inputs.before.sha256"
    codec_snapshot=1
}
