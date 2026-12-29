"""Build and verify a debug-only Android ARM64 NativeActivity APK."""
import argparse
import hashlib
import json
import struct
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import zipfile
from xml.sax.saxutils import quoteattr


WIN = os.name == "nt"
HERE = Path(__file__).resolve().parent
XL = "xl.exe" if WIN else "xl"
SDK = HERE.parent / "release" / ("win_x64" if WIN else "linux_x64")
if HERE.name == "apk" and HERE.parent.name == "toolchains":
    SDK = HERE.parent.parent


def executable(base, name):
    leaf = name + (".exe" if WIN else "")
    path = base / leaf if base else shutil.which(leaf)
    if not path or not Path(path).is_file():
        raise SystemExit(f"Missing {leaf}. Configure the SDK and JAVA_HOME.")
    return str(Path(path).resolve())


def run(*args, cwd=None, timeout=600):
    subprocess.run(list(map(str, args)), cwd=cwd, check=True, timeout=timeout)


def add_assets(apk, folder, work):
    folder = folder.resolve(strict=True)
    if not folder.is_dir():
        raise ValueError("Expected a directory of APK resources")
    names = []
    for path in sorted(folder.rglob("*")):
        if path.is_symlink() or getattr(path, "is_junction", lambda: False)():
            raise ValueError(f"Asset links are unsupported: {path}")
        if not path.is_file() or path.resolve().is_relative_to(work):
            continue
        name = path.relative_to(folder).as_posix()
        if (not path.resolve().is_relative_to(folder) or name == "xl-assets-v1.txt"
                or ".xl-part" in name.split("/") or len(name.encode()) >= 4096
                or any(c in name for c in "\n\r\\")):
            raise ValueError(f"Invalid APK asset path: {name!r}")
        apk.write(path, "assets/" + name, compress_type=zipfile.ZIP_DEFLATED)
        names.append(name + "\n")
    apk.writestr("assets/xl-assets-v1.txt", "".join(names).encode("utf-8"))



def android_elf(path):
    """Inspect the target ELF by program headers, without running it on the host."""
    data = path.read_bytes()
    if len(data) < 64 or data[:6] != b"\x7fELF\x02\x01" or struct.unpack_from("<HH", data, 16) != (3, 183):
        raise ValueError(f"{path} is not an ARM64 shared library")
    pos = struct.unpack_from("<Q", data, 32)[0]
    stride, count = struct.unpack_from("<HH", data, 54)
    if stride < 56 or pos + stride * count > len(data):
        raise ValueError(f"bad ELF headers in {path}")
    loads, dynamic = [], {}
    for i in range(count):
        kind, _, offset, va, _, size, _, align = struct.unpack_from("<II6Q", data, pos + stride * i)
        if offset + size > len(data):
            raise ValueError(f"truncated ELF segment in {path}")
        if kind == 1:
            if align < 16384 or (offset - va) % 16384:
                raise ValueError(f"{path} needs 16 KiB aligned LOAD segments")
            loads.append((va, size, offset))
        if kind == 2:
            if size % 16:
                raise ValueError(f"truncated dynamic table in {path}")
            for tag, value in struct.iter_unpack("<QQ", data[offset:offset+size]):
                if not tag:
                    break
                dynamic.setdefault(tag, []).append(value)
    address = dynamic.get(5, [-1])[0]
    length = dynamic.get(10, [0])[0]
    for va, size, offset in loads:
        if va <= address and address + length <= va + size and length:
            start = offset + address - va
            strings = data[start:start+length]
            break
    else:
        raise ValueError(f"no dynamic string table in {path}")

    def name(index):
        end = strings.find(b"\x00", index)
        if end <= index:
            raise ValueError(f"bad library name in {path}")
        value = strings[index:end].decode("ascii")
        if not re.fullmatch(r"lib[A-Za-z0-9_+.-]+\.so", value):
            raise ValueError(f"invalid Android library name {value}")
        return value

    soname = name(dynamic[14][0]) if 14 in dynamic else path.name
    return soname, [name(i) for i in dynamic.get(1, [])]


def native_bundle(plan, main, sdk, api, libraries, permissions):
    if plan["target"] != "android_arm64" or plan["apiLevel"] != api or not plan.get("activity"):
        raise ValueError("APK target, Activity or minimum API does not match the compiler plan")
    for p in plan["packages"]:
        if p.get("minApi", 0) > api:
            raise ValueError(f"{p['name']} requires API {p['minApi']}")
        manifest = Path(p["dir"]) / "xlang.package.json"
        native = json.loads(manifest.read_text(encoding="utf-8-sig")).get("native", {})
        missing = set(native.get("permissions", [])) - set(permissions)
        if missing:
            raise ValueError(f"{p['name']} requires explicit --permission for {sorted(missing)}")
    platform = Path(plan["sysroot"]) if plan["sysroot"] else sdk
    system = platform / "usr/lib/aarch64-linux-android" / str(api)
    candidates = [main, *libraries]
    for key in ("links", "loadlibs", "projectLinks"):
        candidates.extend(Path(s) for s in plan.get(key, []) if s.endswith(".so") and Path(s).is_absolute())
    result = {}
    while candidates:
        path = candidates.pop().resolve()
        name, needed = android_elf(path)
        if name != path.name:
            raise ValueError(f"{path} does not match SONAME {name}")
        if name in result:
            if path != result[name] and path.read_bytes() != result[name].read_bytes():
                raise ValueError(f"conflicting native dependency {name}")
            continue
        if (system / name).is_file():
            raise ValueError(f"cannot bundle Android platform library {name}")
        result[name] = path
        for dep in needed:
            if (system / dep).is_file() or dep in result or any(p.name == dep for p in candidates):
                continue
            sibling = path.with_name(dep)
            if not sibling.is_file():
                raise ValueError(f"{name} requires {dep}. Supply --native-lib or a matching API sysroot")
            candidates.append(sibling)
    return result


def mobile_dex(plan, bundled):
    """Only the matched SDK supplies executable Java code, never a project package."""
    packages = [p for p in plan["packages"] if p["name"] == "mobile"]
    if not packages:
        return None
    if len(packages) != 1 or packages[0].get("abiVersion") != "1":
        raise ValueError("Unsupported mobile Activity ABI")
    runtime = bundled / "mobile-v1"
    if not (runtime / "runtime.json").is_file() or not (runtime / "classes.dex").is_file():
        raise ValueError("The mobile extension needs the matching SDK Activity. Run tools/stage_mobile.py.")
    record = json.loads((runtime / "runtime.json").read_text(encoding="utf8"))
    dex = (runtime / "classes.dex").read_bytes()
    if (record.get("format") != "xlang-mobile-1" or not dex.startswith(b"dex\n")
            or hashlib.sha256(dex).hexdigest() != record.get("dexSha256")):
        raise ValueError("Invalid SDK mobile Activity delivery")
    bridge = Path(packages[0]["dir"]) / "native/mobile.c"
    if (not bridge.is_file() or hashlib.sha256(bridge.read_bytes().replace(b"\r\n", b"\n")).hexdigest()
            != record.get("bridgeSha256")):
        raise ValueError("The mobile native bridge does not match this SDK Activity")
    return dex


def build(args):
    compile_timeout = getattr(args, "compile_timeout", 600)
    if compile_timeout <= 0:
        raise ValueError("Expected a positive compile timeout in seconds")
    bundled = args.xl.resolve().parent / "toolchains" / "apk"
    sdk = args.sdk or bundled / "android-sdk"
    tools = args.build_tools or sdk / "build-tools" / "35.0.1"
    android = args.android_jar or sdk / "platforms" / "android-35" / "android.jar"
    java_home = args.java_home or bundled / "java"
    java = java_home / "bin" if args.java_home or java_home.is_dir() else None
    aapt = executable(tools, "aapt")
    align = executable(tools, "zipalign")
    signer = tools / "lib/apksigner.jar"
    jvm = executable(java, "java")
    if not signer.is_file() or not android.is_file():
        raise SystemExit("Missing android.jar or apksigner.jar. Configure the Android SDK.")
    if not re.fullmatch(r"[a-zA-Z][a-zA-Z0-9_]*(\.[a-zA-Z][a-zA-Z0-9_]*)+", args.application_id):
        raise SystemExit("Provide a reverse-domain Android application ID.")
    if not args.output.suffix.lower() == ".apk" or args.output.exists():
        raise SystemExit("Choose a new .apk path. Existing files are never replaced.")
    args.output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=args.output.parent, prefix="xl-apk-") as folder:
        work = Path(folder).resolve()
        manifest = work / "AndroidManifest.xml"
        feature = '<uses-feature android:glEsVersion="0x00030000" android:required="true"/>' if args.graphics else ""
        if any(not re.fullmatch(r"android\.permission\.[A-Z_0-9]+", name) for name in args.permission):
            raise ValueError("Expected Android permission names")
        permissions = "\n ".join(f'<uses-permission android:name="{p}"/>' for p in sorted(set(args.permission)))
        lib = work / "libmain.so"
        extra = ["--ndk", args.ndk] if args.ndk else []
        run(args.xl, "build", args.source, "--target", "android_arm64", "--activity",
            "--api-level", args.api_level, "--plan-json", work / "plan.json", "-o", lib, *extra,
            timeout=compile_timeout)
        plan = json.loads((work / "plan.json").read_text(encoding="utf8"))
        sysroot = bundled.parent / "targets/android_arm64/sysroot"
        if args.ndk:
            host = "windows-x86_64" if WIN else "linux-x86_64"
            sysroot = args.ndk / "toolchains/llvm/prebuilt" / host / "sysroot"
        libraries = native_bundle(plan, lib, sysroot, args.api_level, args.native_lib, args.permission)
        dex = mobile_dex(plan, bundled)
        activity = "org.xlang.mobile.MobileActivity" if dex else "android.app.NativeActivity"
        has_code = "true" if dex else "false"
        manifest.write_text(f"""<manifest xmlns:android="http://schemas.android.com/apk/res/android"
 package="{args.application_id}" android:versionCode="1" android:versionName="1.0">
 <uses-sdk android:minSdkVersion="{args.api_level}" android:targetSdkVersion="35"/>
 {feature}
 {permissions}
 <application android:label={quoteattr(args.label or args.source.stem)} android:hasCode="{has_code}"
     android:debuggable="true" android:allowBackup="false">
  <activity android:name="{activity}" android:exported="true"
      android:configChanges="keyboardHidden|orientation|screenSize|screenLayout|smallestScreenSize|density">
   <meta-data android:name="android.app.lib_name" android:value="main"/>
   <intent-filter>
    <action android:name="android.intent.action.MAIN"/>
    <category android:name="android.intent.category.LAUNCHER"/>
   </intent-filter>
  </activity>
 </application>
</manifest>
""", encoding="utf-8")
        raw, aligned, signed = (work / f"{name}.apk" for name in ("raw", "aligned", "signed"))
        # Windows aapt and zipalign can misread non-ASCII paths in argv.
        # Pass local filenames from the private work directory instead.
        platform = android.resolve()
        if WIN and not str(platform).isascii():
            shutil.copyfile(platform, work / "android.jar")
            platform = "android.jar"
        run(aapt, "package", "-M", manifest.name, "-I", platform, "-F", raw.name, cwd=work)
        with zipfile.ZipFile(raw, "a") as apk:
            for name, path in sorted(libraries.items()):
                apk.write(path, "lib/arm64-v8a/" + name, compress_type=zipfile.ZIP_STORED)
            if dex:
                apk.writestr("classes.dex", dex, compress_type=zipfile.ZIP_DEFLATED)
            if args.assets:
                add_assets(apk, args.assets, work)
        run(align, "-P", "16", "4", raw.name, aligned.name, cwd=work)
        # This tool never opens a release signing identity. Use a disposable
        # debug certificate or an explicitly selected reusable debug key.
        key = args.debug_keystore or work / "debug.jks"
        if not key.exists():
            run(executable(java, "keytool"), "-genkeypair", "-alias", "androiddebugkey",
                "-keystore", key, "-keyalg", "RSA", "-keysize", "2048", "-validity", "3650",
                "-storepass", "android", "-keypass", "android", "-dname", "CN=Android Debug,O=Android,C=US")
        run(jvm, "-jar", signer, "sign", "--ks", key, "--ks-key-alias", "androiddebugkey",
            "--ks-pass", "pass:android", "--out", signed, aligned)
        run(jvm, "-jar", signer, "verify", "--verbose", signed)
        run(align, "-c", "-P", "16", "4", signed.name, cwd=work)
        with signed.open("rb") as src, args.output.open("xb") as dest:
            shutil.copyfileobj(src, dest)
    print(f"Android ARM64 debug APK created at {args.output}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("--compile-timeout", type=int, default=600,
                        help="Time limit in seconds for xl build only (default 600)")
    parser.add_argument("--xl", type=Path, default=SDK / XL)
    parser.add_argument("--sdk", type=Path, default=os.getenv("ANDROID_HOME") or os.getenv("ANDROID_SDK_ROOT"))
    parser.add_argument("--java-home", type=Path, default=os.getenv("JAVA_HOME"))
    parser.add_argument("--build-tools", type=Path)
    parser.add_argument("--android-jar", type=Path)
    parser.add_argument("--ndk", type=Path)
    parser.add_argument("--api-level", type=int, choices=range(21, 36), default=24)
    parser.add_argument("--application-id", required=True)
    parser.add_argument("--label")
    parser.add_argument("--debug-keystore", type=Path)
    parser.add_argument("--assets", type=Path)
    parser.add_argument("--permission", action="append", default=[])
    parser.add_argument("--native-lib", type=Path, action="append", default=[])
    parser.add_argument("--graphics", action="store_true", help="Require OpenGL ES 3 for XGE")
    parser.add_argument("-o", "--output", type=Path, required=True)
    build(parser.parse_args())
