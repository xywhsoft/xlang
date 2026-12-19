package org.xlang.mobile;

import android.app.NativeActivity;
import android.content.ContentResolver;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import java.io.File;
import java.io.IOException;
import java.io.InputStream;
import java.util.Arrays;

/** The same Activity works with the plain and the XGE native entry points. */
public final class MobileActivity extends NativeActivity implements MobileHost.Port {
    private static native void bind(Class<?> host);
    private final Handler main = new Handler(Looper.getMainLooper());

    @Override protected void onCreate(Bundle state) {
        // NativeActivity starts native code during super.onCreate. Publish first.
        System.loadLibrary("main");
        bind(MobileHost.class);
        MobileHost.attach(this);
        super.onCreate(state);
    }

    @Override protected void onStart() {
        super.onStart();
        MobileHost.lifecycle(this, MobileHost.STARTED);
    }

    @Override protected void onResume() {
        super.onResume();
        MobileHost.lifecycle(this, MobileHost.ACTIVE);
    }

    @Override protected void onPause() {
        MobileHost.lifecycle(this, MobileHost.PAUSED);
        super.onPause();
    }

    @Override protected void onStop() {
        MobileHost.lifecycle(this, MobileHost.STOPPED);
        super.onStop();
    }

    @Override protected void onDestroy() {
        MobileHost.lifecycle(this, MobileHost.DESTROYED);
        super.onDestroy();
    }

    @Override public void enqueue(final MobileHost.Request request) {
        if (!main.post(new Runnable() {
            @Override public void run() { launch(request); }
        })) MobileHost.finish(request, MobileHost.FAILED, null);
    }

    private void launch(MobileHost.Request request) {
        if (!MobileHost.start(this, request)) return;
        try {
            if (request.limit != 0) {
                Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT);
                intent.addCategory(Intent.CATEGORY_OPENABLE);
                intent.setType(request.argument);
                startActivityForResult(intent, request.code);
                return;
            }
            String name = request.argument;
            String[] declared = getPackageManager().getPackageInfo(
                    getPackageName(), PackageManager.GET_PERMISSIONS).requestedPermissions;
            if (declared == null || !Arrays.asList(declared).contains(name)) {
                MobileHost.finish(request, MobileHost.UNDECLARED, null);
            } else if (checkCallingOrSelfPermission(name) == PackageManager.PERMISSION_GRANTED) {
                MobileHost.finish(request, MobileHost.GRANTED, null);
            } else if (Build.VERSION.SDK_INT >= 23) {
                requestPermissions(new String[] {name}, request.code);
            } else {
                MobileHost.finish(request, MobileHost.DENIED, null);
            }
        } catch (PackageManager.NameNotFoundException | RuntimeException error) {
            MobileHost.finish(request, MobileHost.FAILED, null);
        }
    }

    @Override public void onRequestPermissionsResult(int code, String[] names, int[] results) {
        MobileHost.Request request = MobileHost.match(this, code, true);
        if (request == null) {
            super.onRequestPermissionsResult(code, names, results);
            return;
        }
        int result = MobileHost.CANCELLED;
        if (names.length == 1 && results.length == 1 && request.argument.equals(names[0])) {
            result = results[0] == PackageManager.PERMISSION_GRANTED
                    ? MobileHost.GRANTED : MobileHost.DENIED;
        }
        MobileHost.finish(request, result, null);
    }

    @Override protected void onActivityResult(int code, int status, Intent data) {
        final MobileHost.Request request = MobileHost.match(this, code, false);
        if (request == null) {
            super.onActivityResult(code, status, data);
            return;
        }
        if (status == RESULT_CANCELED) {
            MobileHost.finish(request, MobileHost.CANCELLED, null);
            return;
        }
        final Uri uri = data == null ? null : data.getData();
        if (status != RESULT_OK || uri == null || !"content".equals(uri.getScheme())) {
            MobileHost.finish(request, MobileHost.FAILED, null);
            return;
        }
        try {
            final ContentResolver resolver = getApplicationContext().getContentResolver();
            final File cache = getCacheDir();
            new Thread(new Runnable() {
                @Override public void run() {
                    try {
                        MobileHost.copy(request, cache, resolver.openInputStream(uri));
                    } catch (IOException | RuntimeException error) {
                        MobileHost.finish(request, MobileHost.FAILED, null);
                    }
                }
            }, "xl-document").start();
        } catch (RuntimeException error) {
            MobileHost.finish(request, MobileHost.FAILED, null);
        }
    }

    @Override public boolean asset(String name) {
        // Reject stale copies left behind by a previous APK version.
        try (InputStream input = getAssets().open(name)) {
            return input != null;
        } catch (IOException | RuntimeException error) {
            return false;
        }
    }
}
