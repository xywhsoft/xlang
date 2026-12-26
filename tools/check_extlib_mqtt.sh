#!/usr/bin/env bash
set -euo pipefail

# Linux 独立 C 门禁，不重建编译器，不使用共享对象目录。
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
cd "$root"
work="$root/build/test/mqtt_linux_guard"
mkdir -p "$work"
cc=${CC:-gcc}
examples=release/win_x64/examples/extlibs/net
inputs=(lib/xrt/xrt.h release/win_x64/extlibs/xmqtt/vendor/xmqtt.h
        "$examples"/mqtt_311.h "$examples"/mqtt{,_tcp}_c.c
        "$examples"/mqtt{,_tcp}.expected.txt tools/check_extlib_mqtt.sh)
flags=(-std=c11 -D_GNU_SOURCE -DXRT_IMPLEMENTATION -O1 -g -Wall -Wextra -Werror -Ilib/xrt
       -fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie -no-pie -pthread)
export ASAN_OPTIONS=detect_leaks=1:halt_on_error=1
export UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1

sha256sum "${inputs[@]}" > "$work/inputs.before.sha256"
"$cc" --version > "$work/compiler.txt"
for example in mqtt mqtt_tcp
do
    "$cc" "${flags[@]}" "$examples/${example}_c.c" -lm -ldl -o "$work/$example"
    timeout 30s "$work/$example" > "$work/$example.log"
    diff -u --strip-trailing-cr "$examples/$example.expected.txt" "$work/$example.log"
done
sha256sum "${inputs[@]}" > "$work/inputs.after.sha256"
diff -u "$work/inputs.before.sha256" "$work/inputs.after.sha256"
printf 'MQTT Linux C ASan/UBSan gate: PASS\n'
