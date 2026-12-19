"""Exercise the real mobile Activity, native entry and JNI dispatch on a host JVM."""
import argparse
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

from stage_mobile import ROOT, JAVA, PACKAGE, SDK, compile_java, executable

TEST = ROOT / "test/android/mobile"

# Only Android framework calls are substituted. Handler.drain models the UI thread.
STUBS = {
    "os.Bundle": "public class Bundle {}",
    "os.Build": "public class Build { public static class VERSION { public static int SDK_INT = 35; } }",
    "os.Looper": "public class Looper { public static Looper getMainLooper(){return new Looper();} }",
    "os.Handler": """
public class Handler {
    private static final java.util.Queue<Runnable> jobs = new java.util.ArrayDeque<>();
    public Handler(Looper looper) {}
    public boolean post(Runnable job) { return jobs.add(job); }
    public static void drain() { while (!jobs.isEmpty()) jobs.remove().run(); }
}""",
    "net.Uri": """
public class Uri {
    private final String scheme;
    public Uri(String value) { scheme = value; }
    public String getScheme() { return scheme; }
}""",
    "content.Intent": """
public class Intent {
    public static final String CATEGORY_OPENABLE = "openable", ACTION_OPEN_DOCUMENT = "open";
    private android.net.Uri uri;
    public String mime;
    public Intent() {}
    public Intent(String action) { if (!action.equals(ACTION_OPEN_DOCUMENT)) throw new AssertionError(); }
    public Intent addCategory(String category) { return this; }
    public Intent setType(String type) { mime = type; return this; }
    public Intent setData(android.net.Uri value) { uri = value; return this; }
    public android.net.Uri getData() { return uri; }
}""",
    "content.pm.PackageManager": """
public class PackageManager {
    public static final int GET_PERMISSIONS = 4096, PERMISSION_GRANTED = 0;
    public static class NameNotFoundException extends Exception { private static final long serialVersionUID = 1; }
    public final String[] requestedPermissions = {"android.permission.CAMERA"};
    public PackageManager getPackageInfo(String name, int flags) throws NameNotFoundException { return this; }
}""",
    "content.ContentResolver": """
public class ContentResolver {
    private final byte[] bytes;
    public ContentResolver(byte[] data){ bytes = data; }
    public java.io.InputStream openInputStream(android.net.Uri uri) throws java.io.IOException {
        if (bytes == null) throw new java.io.IOException();
        return new java.io.ByteArrayInputStream(bytes);
    }
}""",
    "app.NativeActivity": """
import android.os.Bundle;
import android.content.Intent;
import android.content.pm.PackageManager;
public class NativeActivity {
    public static final int RESULT_CANCELED = 0, RESULT_OK = -1;
    public int code;
    public String permission, filter;
    public boolean granted;
    public java.io.File cache;
    public byte[] input = {0, 1, 2, -1, 3};
    protected void onCreate(Bundle state) {}
    protected void onStart() {}
    protected void onResume() {}
    protected void onPause() {}
    protected void onStop() {}
    protected void onDestroy() {}
    protected void onActivityResult(int code, int status, Intent data) {}
    public void onRequestPermissionsResult(int code, String[] names, int[] values) {}
    public void requestPermissions(String[] names, int id) { permission = names[0]; code = id; }
    public void startActivityForResult(Intent intent, int id) { filter = intent.mime; code = id; }
    public int checkCallingOrSelfPermission(String name) { return granted ? 0 : -1; }
    public PackageManager getPackageManager() { return new PackageManager(); }
    public String getPackageName() { return "org.xlang.fixture"; }
    public java.io.File getCacheDir() { return cache; }
    public NativeActivity getApplicationContext() { return this; }
    public android.content.ContentResolver getContentResolver() { return new android.content.ContentResolver(input); }
    public NativeActivity getAssets() { return this; }
    public java.io.InputStream open(String name) throws java.io.IOException {
        if (!"资源/示例.txt".equals(name)) throw new java.io.IOException();
        return new java.io.ByteArrayInputStream(new byte[0]);
    }
}"""
}


def verify(sdk, ecj):
    jvm = executable(sdk / "toolchains/apk/java/bin", "java")
    with tempfile.TemporaryDirectory() as tmp:
        work = Path(tmp)
        sources = []
        for name, body in STUBS.items():
            package, leaf = name.rsplit(".", 1)
            target = work / (leaf + ".java")
            target.write_text(f"package android.{package};\n{body}\n", encoding="utf8")
            sources.append(target)
        compile_java(jvm, ecj, None, work, [*sources, *sorted(JAVA.glob("*.java")), TEST / "HostTest.java"])
        shutil.copyfile(sdk / "toolchains/targets/android_arm64/sysroot/usr/include/jni.h", work / "jni.h")
        library = "main.dll" if os.name == "nt" else "libmain.so"
        subprocess.run(["gcc", "-std=c11", "-shared", "-O2", "-fPIC", "-pthread", "-I.",
                        "-DXL_MOBILE_HOST_TEST", PACKAGE / "native/mobile.c", TEST / "bridge.c",
                        "-o", library], check=True, cwd=work, timeout=90)
        result = subprocess.run([jvm, "-Xcheck:jni", "-Djava.library.path=.", "-cp", ".",
                                 "org.xlang.mobile.HostTest", "中文缓存"], cwd=work, timeout=120,
                                stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        text = result.stdout.decode("utf8", errors="replace")
        baseline, marker, activity = text.partition("MOBILE_JNI_BEGIN")
        if baseline.strip():
            print(baseline.strip())
        if result.returncode or not marker or "MOBILE_JNI_ACTIVITY_OK" not in activity or "WARNING" in activity:
            raise RuntimeError(text)
        print(activity.strip())


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sdk", type=Path, default=SDK)
    parser.add_argument("--ecj", type=Path)
    args = parser.parse_args()
    verify(args.sdk.resolve(), args.ecj)
