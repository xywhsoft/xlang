"""Assemble an offline mobile extension and precompiled Android Activity for an xlang SDK."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import tempfile

from build_android_apk import SDK, executable

ROOT = Path(__file__).resolve().parents[1]
PACKAGE = ROOT / "lib/bindings/mobile"
JAVA = ROOT / "tools/android/mobile"


def compile_java(jvm, ecj, android, classes, sources):
    if ecj:
        compiler = [jvm, "-jar", ecj, "-1.8"]
    else:
        compiler = [executable(None, "javac"), "-source", "8", "-target", "8"]
    if android:
        compiler += ["-bootclasspath", android]
    subprocess.run([*compiler, "-proc:none", "-encoding", "UTF-8", "-d", classes,
                    *sources], check=True, timeout=180)


def build(output, sdk, d8, ecj=None):
    apk = sdk / "toolchains/apk"
    jvm = executable(apk / "java/bin", "java")
    android = apk / "android-sdk/platforms/android-35/android.jar"
    if output.exists():
        raise ValueError("Choose an unused SDK overlay directory")
    output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output.parent) as tmp:
        work = Path(tmp)
        classes = work / "classes"
        classes.mkdir()
        sources = sorted(JAVA.glob("*.java"))
        compile_java(jvm, ecj, android, classes, sources)
        tree = work / "overlay"
        runtime = tree / "toolchains/apk/mobile-v1"
        runtime.mkdir(parents=True)
        subprocess.run([jvm, "-cp", d8, "com.android.tools.r8.D8", "--release", "--min-api", "21",
                        "--lib", android, "--output", runtime, *sorted(classes.rglob("*.class"))],
                       check=True, timeout=180)
        dex = (runtime / "classes.dex").read_bytes()
        if not dex.startswith(b"dex\n") or b"Lorg/xlang/mobile/MobileActivity;" not in dex:
            raise ValueError("D8 did not produce the mobile Activity")
        if list(runtime.glob("classes[0-9]*.dex")):
            raise ValueError("Expected a single mobile DEX")
        bridge = (PACKAGE / "native/mobile.c").read_bytes().replace(b"\r\n", b"\n")
        record = dict(format="xlang-mobile-1", dexSha256=hashlib.sha256(dex).hexdigest(),
                      bridgeSha256=hashlib.sha256(bridge).hexdigest())
        (runtime / "runtime.json").write_text(json.dumps(record, indent=2) + "\n", encoding="utf8")
        shutil.copyfile(ROOT / "tools/build_android_apk.py", runtime.parent / "build_android_apk.py")
        for dest in (tree / "extlibs/mobile", tree / "toolchains/packages/common/mobile"):
            shutil.copytree(PACKAGE, dest)
        tree.rename(output)
    return record


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sdk", type=Path, default=SDK)
    parser.add_argument("--d8", type=Path, default=ROOT / "build/cross/android-sdk/android-15/lib/d8.jar")
    parser.add_argument("--ecj", type=Path, help="Eclipse compiler jar. Otherwise use javac on PATH.")
    parser.add_argument("--output", type=Path, required=True, help="Fresh overlay with the same layout as the SDK")
    args = parser.parse_args()
    print(json.dumps(build(args.output, args.sdk, args.d8, args.ecj)))
