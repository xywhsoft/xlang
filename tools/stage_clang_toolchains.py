"""Assemble the Windows host SDK from unpacked build inputs into a new directory."""
import argparse
import hashlib
from pathlib import Path
import shutil
import zipfile


def copy(src, dest, *names):
    for name in names:
        target = dest / name
        target.parent.mkdir(parents=True, exist_ok=True)
        if (src / name).is_dir():
            shutil.copytree(src / name, target)
        else:
            shutil.copy2(src / name, target)


def stage_compilers(args):
    ndk = args.inputs / "android-ndk-r27d"
    prebuilt = ndk / "toolchains/llvm/prebuilt/windows-x86_64"
    llvm = args.output / "llvm"
    copy(prebuilt / "bin", llvm / "bin", "clang.exe", "ld.lld.exe", "llvm-ar.exe",
         "libwinpthread-1.dll", "libxml2.dll")
    copy(prebuilt, llvm, "NOTICE", "BUILD_INFO", "AndroidVersion.txt", "clang_source_info.md",
         "MODULE_LICENSE_APACHE2", "MODULE_LICENSE_MIT", "MODULE_LICENSE_BSD_LIKE",
         *[p.name for p in prebuilt.glob("manifest_*.xml")])
    copy(ndk, llvm / "ndk", "NOTICE", "NOTICE.toolchain", "source.properties", "meta")
    resources = "lib/clang/18"
    copy(prebuilt / resources, llvm / resources, "include",
         "lib/linux/libclang_rt.builtins-aarch64-android.a",
         "lib/linux/aarch64/libunwind.a", "lib/linux/aarch64/libatomic.a")
    msys = args.inputs / "clang64"
    copy(msys / "lib/clang/23", llvm / resources, "lib/windows/libclang_rt.builtins-x86_64.a")
    copy(msys, llvm, "share/licenses/compiler-rt")

    targets = args.output / "targets"
    android = targets / "android_arm64/sysroot/usr"
    shutil.copytree(prebuilt / "sysroot/usr/include", android / "include",
                    ignore=shutil.ignore_patterns("arm-linux-androideabi", "i686-linux-android",
                                                  "riscv64-linux-android", "x86_64-linux-android"))
    copy(prebuilt / "sysroot/usr", android, "lib/aarch64-linux-android")

    win = targets / "win_x64"
    copy(args.mingw, win, "COPYING.MinGW-w64-runtime.txt", "VERSION.txt")
    copy(msys, win, "share/licenses/winpthreads")
    # Only the MinGW C headers, CRT objects and libraries. Omit binutils and GCC.
    shutil.copytree(args.mingw / "include", win / "sysroot/include",
                    ignore=shutil.ignore_patterns("ansidecl.h", "bfd*.h", "ctf.h", "ctf-api.h",
                                                  "diagnostics.h", "dis-asm.h", "plugin-api.h",
                                                  "sframe*.h", "symcat.h"))
    libs = args.mingw / "lib"
    copy(libs, win / "sysroot/lib", *[p.name for p in libs.iterdir()
         if p.suffix in (".a", ".o") and p.stem not in
         {"libbfd", "libctf", "libctf-nobfd", "libopcodes", "libsframe"}])

    linux = targets / "linux_x64"
    copy(args.inputs, linux, "sysroot")
    shutil.copytree(args.linux_notices, linux / "sysroot/usr/share", dirs_exist_ok=True)


def stage_apk(args):
    apk = args.output / "apk"
    sdk = apk / "android-sdk"
    copy(args.inputs / "android-sdk/android-15", sdk / "build-tools/35.0.1",
         "aapt.exe", "zipalign.exe", "lib/apksigner.jar", "NOTICE.txt", "source.properties")
    copy(args.inputs / "android-sdk/android-35", sdk / "platforms/android-35",
         "android.jar", "source.properties", "sdk.properties", "build.prop")
    shutil.copytree(args.inputs / "jre/jdk4py/java-runtime", apk / "java")
    copy(args.inputs / "jre/jdk4py-17.0.9.2.dist-info", apk / "java/jdk4py", "LICENSE", "METADATA")
    # Official python-3.14.11-embed-amd64.zip. Keep Python isolated via its ._pth file.
    if hashlib.sha256(args.python_zip.read_bytes()).hexdigest() != (
            "52b9775fe08eb7344068fb2ea161482cd78fdccbbe921603271cd60aaaec5964"):
        raise ValueError("Unexpected embedded Python archive")
    with zipfile.ZipFile(args.python_zip) as archive:
        archive.extractall(apk / "python")
    copy(Path(__file__).resolve().parent, apk, "build_android_apk.py")
    (apk / "build.cmd").write_bytes(
        b'@echo off\r\n"%~dp0python\\python.exe" -I "%~dp0build_android_apk.py" %*\r\n')


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--inputs", type=Path, default=Path("build/cross"))
    parser.add_argument("--mingw", type=Path, required=True, help="w64devkit 2.5.0")
    parser.add_argument("--linux-notices", type=Path, required=True, help="Debian usr/share notices")
    parser.add_argument("--python-zip", type=Path, help="Include APK packaging with embedded Python")
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=False)
    stage_compilers(args)
    if args.python_zip:
        stage_apk(args)
