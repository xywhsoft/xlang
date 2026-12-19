package org.xlang.mobile;

import android.content.Intent;
import android.net.Uri;
import android.os.Build;
import android.os.Handler;
import java.io.File;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.Arrays;
import static org.xlang.mobile.MobileHost.*;

/** Run the Activity callbacks against the host JVM's test-only Android substitutes. */
public final class HostTest {
    private static final String CAMERA = "android.permission.CAMERA";
    private static native long call(int op, long id, byte[] bytes);
    private static native byte[] path(long id);

    private static long command(int op, long id, String text) {
        return call(op, id, text.getBytes(StandardCharsets.UTF_8));
    }

    private static long command(int op, long id) { return command(op, id, ""); }
    private static long status(long id) { return command(4, id); }
    private static void check(boolean ok) { if (!ok) throw new AssertionError(); }
    private static void done(long id, int state) {
        check(id > 0 && status(id) == state && command(5, id) == 1 && status(id) == 0);
    }

    private static void permissions(MobileActivity a) {
        long first = command(2, 0, CAMERA);
        check(first > 0 && status(first) == PENDING && a.code == 0);
        check(command(3, 10, "*/*") == 0 && command(5, first) == 0);
        a.onStart();
        a.onResume();
        Handler.drain();
        check(a.code != 0 && CAMERA.equals(a.permission));
        a.onRequestPermissionsResult(a.code + 1, new String[]{CAMERA}, new int[]{0});
        check(status(first) == PENDING);
        a.onRequestPermissionsResult(a.code, new String[]{CAMERA}, new int[]{-1});
        done(first, DENIED);
        long granted = command(2, 0, CAMERA);
        Handler.drain();
        a.onRequestPermissionsResult(a.code, new String[]{CAMERA}, new int[]{0});
        done(granted, GRANTED);
        long cancelled = command(2, 0, CAMERA);
        Handler.drain();
        a.onRequestPermissionsResult(a.code, new String[0], new int[0]);
        done(cancelled, CANCELLED);
        long undeclared = command(2, 0, "android.permission.RECORD_AUDIO");
        Handler.drain();
        done(undeclared, UNDECLARED);
        a.granted = true;
        long existing = command(2, 0, CAMERA);
        Handler.drain();
        done(existing, GRANTED);
        a.granted = false;
        Build.VERSION.SDK_INT = 21;
        long legacy = command(2, 0, CAMERA);
        Handler.drain();
        done(legacy, DENIED);
        Build.VERSION.SDK_INT = 35;
    }

    private static long pick(MobileActivity a, long limit) {
        long ticket = command(3, limit, "text/plain");
        Handler.drain();
        check(ticket > 0 && status(ticket) == PENDING);
        check("text/plain".equals(a.filter));
        return ticket;
    }

    private static void waitFor(long ticket) throws InterruptedException {
        for (int i = 0; status(ticket) == PENDING && i < 3000; ++i) Thread.sleep(5);
    }

    private static void documents(MobileActivity a) throws Exception {
        check(command(3, 0, "*/*") == 0 && command(3, 1, "*") == 0);
        long cancelled = pick(a, 32);
        a.onActivityResult(a.code, 0, null);
        done(cancelled, CANCELLED);
        long invalid = pick(a, 32);
        a.onActivityResult(a.code, -1, new Intent().setData(new Uri("file")));
        done(invalid, FAILED);
        Intent source = new Intent().setData(new Uri("content"));
        long aborted = pick(a, 32);
        int oldCode = a.code;
        check(command(10, aborted) == 1);
        done(aborted, CANCELLED);
        long small = pick(a, 3);
        a.onActivityResult(oldCode, -1, source);
        check(status(small) == PENDING);
        a.onActivityResult(a.code, -1, source);
        waitFor(small);
        done(small, TOO_LARGE);
        long exact = pick(a, a.input.length);
        a.onActivityResult(a.code, -1, source);
        waitFor(exact);
        check(status(exact) == SELECTED);
        File file = new File(new String(path(exact), StandardCharsets.UTF_8));
        check(file.isAbsolute() && file.getParentFile().equals(a.cache));
        check(Arrays.equals(Files.readAllBytes(file.toPath()), a.input));
        done(exact, SELECTED);
        check(!file.exists() && path(exact).length == 0);
        a.input = null;
        long error = pick(a, 32);
        a.onActivityResult(a.code, -1, source);
        waitFor(error);
        done(error, FAILED);
    }

    public static void main(String[] args) throws Exception {
        // Isolate any JDK NetworkInterface warnings during first temp-file initialization.
        check(File.createTempFile("java-baseline-", ".tmp", new File(".")).delete());
        System.out.println("MOBILE_JNI_BEGIN");
        MobileActivity a = new MobileActivity();
        a.onCreate(null);
        a.cache = new File(args[0]).getAbsoluteFile();
        check(a.cache.mkdirs());
        check(command(1, 0) == 1 && command(9, 0, "资源/示例.txt") == 1);
        check(command(9, 0, "old.txt") == 0);
        long one = command(6, 0), two = command(6, 0);
        check(one > 0 && two != one && command(7, one) == CREATED);
        permissions(a);
        check(command(7, two) == CREATED && command(7, one) == STARTED);
        check(command(7, one) == ACTIVE && command(7, one) == 0);
        check(command(8, two) == 1);
        documents(a);
        for (int i = 0; i < 18; ++i) { a.onPause(); a.onResume(); }
        check(command(7, one) == OVERFLOW && command(7, one) == PAUSED);
        check(command(8, one) == 1);
        long changes = command(6, 0);
        long pending = pick(a, 8);
        a.onPause();
        a.onStop();
        MobileActivity b = new MobileActivity();
        b.onCreate(null);
        a.onDestroy();
        done(pending, CANCELLED);
        check(command(1, 0) == 1);
        for (int state : new int[]{ACTIVE, PAUSED, STOPPED, DESTROYED, CREATED})
            check(command(7, changes) == state);
        b.onDestroy();
        check(command(7, changes) == DESTROYED && command(1, 0) == 0);
        check(command(8, changes) == 1);
        check(a.cache.list().length == 0);
        System.out.println("MOBILE_JNI_ACTIVITY_OK");
    }
}
