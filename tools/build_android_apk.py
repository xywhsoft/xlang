"""Build and verify a debug-only Android ARM64 NativeActivity APK."""
import argparse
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


def run(*args, cwd=None):
    subprocess.run(list(map(str, args)), cwd=cwd, check=True, timeout=600)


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


def build(args):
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
        manifest.write_text(f"""<manifest xmlns:android="http://schemas.android.com/apk/res/android"
 package="{args.application_id}" android:versionCode="1" android:versionName="1.0">
 <uses-sdk android:minSdkVersion="{args.api_level}" android:targetSdkVersion="35"/>
 {feature}
 <application android:label={quoteattr(args.label or args.source.stem)} android:hasCode="false"
     android:debuggable="true" android:allowBackup="false">
  <activity android:name="android.app.NativeActivity" android:exported="true"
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
        lib = work / "libmain.so"
        extra = ["--ndk", args.ndk] if args.ndk else []
        run(args.xl, "build", args.source, "--target", "android_arm64", "--activity",
            "--api-level", args.api_level, "-o", lib, *extra)
        raw, aligned, signed = (work / f"{name}.apk" for name in ("raw", "aligned", "signed"))
        # Windows aapt and zipalign can misread non-ASCII paths in argv.
        # Pass local filenames from the private work directory instead.
        platform = android.resolve()
        if WIN and not str(platform).isascii():
            shutil.copyfile(platform, work / "android.jar")
            platform = "android.jar"
        run(aapt, "package", "-M", manifest.name, "-I", platform, "-F", raw.name, cwd=work)
        with zipfile.ZipFile(raw, "a") as apk:
            apk.write(lib, "lib/arm64-v8a/libmain.so", compress_type=zipfile.ZIP_STORED)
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
    parser.add_argument("--graphics", action="store_true", help="Require OpenGL ES 3 for XGE")
    parser.add_argument("-o", "--output", type=Path, required=True)
    build(parser.parse_args())
