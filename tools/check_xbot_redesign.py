#!/usr/bin/env python3
"""Bounded local Windows regression for the current xbot source candidate."""
import os
import pathlib
import subprocess
import tempfile

ROOT = pathlib.Path(__file__).resolve().parent.parent
XL = ROOT / "release" / "win_x64" / "xl.exe"
BINDINGS = ROOT / "lib" / "bindings"


def run(args, env):
    print("+", " ".join(map(str, args)), flush=True)
    subprocess.run([str(x) for x in args], cwd=ROOT, env=env, check=True, timeout=90)


def main():
    if os.name != "nt" or not XL.is_file():
        raise SystemExit("Requires Windows and release/win_x64/xl.exe")
    env = os.environ.copy()
    env["XLANG_PACKAGE_PATH"] = str(BINDINGS)
    tests = [
        BINDINGS / "xbot/test/types_test.xl",
        BINDINGS / "xbot/test/image_api_test.xl",
        BINDINGS / "xbot/test/device_api_test.xl",
        BINDINGS / "xbot/test/web_device_test.xl",
        BINDINGS / "xbot.vlx/test/offline.xl",
        BINDINGS / "xbot.vlx/test/request_offline.xl",
        BINDINGS / "xbot.hash/test/hash_test.xl",
    ]
    with tempfile.TemporaryDirectory(prefix="xbot-check-") as temp:
        temp = pathlib.Path(temp)
        for index, test in enumerate(tests):
            run([XL, "check", test], env)
            run([XL, "run", test], env)
            exe = temp / f"xbot-{index}.exe"
            run([XL, "build", test, "-o", exe], env)
            run([exe], env)
        image_test = temp / "image.exe"
        run(["gcc", "-std=c11", "-Wall", "-Wextra", "-Werror", "-pedantic", "-O2",
             BINDINGS / "xbot/native/xbot_image.c", BINDINGS / "xbot/test/image_test.c",
             "-lm", "-o", image_test], env)
        run([image_test], env)
        mask_test = temp / "mask.exe"
        run(["gcc", "-std=c11", "-Wall", "-Wextra", "-Werror", "-pedantic", "-O2",
             BINDINGS / "xbot/native/xbot_color_mask.c", BINDINGS / "xbot/test/color_mask_test.c",
             "-lm", "-o", mask_test], env)
        run([mask_test], env)
        win_test = temp / "win.exe"
        run(["gcc", "-std=c11", "-Wall", "-Wextra", "-Werror",
             BINDINGS / "xbot/test/windows_test.c", "-lgdi32", "-luser32", "-o", win_test], env)
        run([win_test], env)
        dxgi_test = temp / "dxgi.exe"
        run(["gcc", "-std=c11", "-Wall", "-Wextra", "-Werror", "-DXBOT_TEST_XRT_IMPLEMENTATION",
             "-I" + str(ROOT / "lib/xrt"), BINDINGS / "xbot/test/windows_dxgi_test.c",
             "-lws2_32", "-lbcrypt", "-lcrypt32", "-ladvapi32", "-luser32", "-lgdi32", "-o", dxgi_test], env)
        run([dxgi_test], env)
        for name in ("windows_message_test", "windows_print_test"):
            exe = temp / (name + ".exe")
            run(["gcc", "-std=c11", "-Wall", "-Wextra", "-Werror", "-pedantic",
                 BINDINGS / "xbot/test" / (name + ".c"), "-lgdi32", "-luser32", "-o", exe], env)
            run([exe], env)
        impl = temp / "xrt.c"
        impl.write_text('#define XRT_IMPLEMENTATION\n#include "xrt.h"\n', encoding="utf-8")
        find_test = temp / "find.exe"
        run(["gcc", "-std=c11", "-Wall", "-Wextra", "-Werror", "-DXRT_MODULE_UNICODE",
             "-I" + str(ROOT / "lib/xrt"), BINDINGS / "xbot/native/xbot_win_find.c",
             BINDINGS / "xbot/test/windows_find_test.c", impl, "-luser32", "-lws2_32",
             "-lbcrypt", "-lcrypt32", "-ladvapi32", "-o", find_test], env)
        run([find_test], env)
        adb_test = temp / "adb.exe"
        run(["gcc", "-std=c11", "-O1", "-DXRT_MODULE_PROCESS_RUN", "-DXRT_MODULE_UNICODE", "-DXRT_MODULE_CODEC_BASE64", "-I" + str(ROOT / "lib/xrt"),
             "-I" + str(BINDINGS / "xbot/include"), BINDINGS / "xbot/native/xbot_adb.c",
             BINDINGS / "xbot/test/adb_test.c", impl, "-lws2_32", "-lbcrypt", "-lcrypt32",
             "-ladvapi32", "-o", adb_test], env)
        run([adb_test], env)
    print("xbot local offline checks passed; OCR and real devices need separate checks")


if __name__ == "__main__":
    main()
