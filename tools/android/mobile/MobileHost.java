package org.xlang.mobile;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;
import java.util.ArrayDeque;
import java.util.HashMap;
import java.util.Map;

/** Process-local request tickets and lifecycle mailboxes shared by native and XGE hosts. */
final class MobileHost {
    interface Port {
        void enqueue(Request request);
        boolean asset(String name);
    }

    static final int PENDING = 1, GRANTED = 2, DENIED = 3, SELECTED = 4,
            CANCELLED = 5, FAILED = 6, TOO_LARGE = 7, UNDECLARED = 8;
    static final int CREATED = 1, STARTED = 2, ACTIVE = 3, PAUSED = 4,
            STOPPED = 5, DESTROYED = 6, OVERFLOW = 7;
    private static final int LIMIT = 32;
    private static final int MAX_BYTES = 64 * 1024 * 1024;

    static final class Request {
        final long id;
        final int code;
        final String argument;
        final long limit; // Zero denotes a permission request.
        private int status = PENDING;
        private boolean sent;
        private File file;

        Request(long id, String value, long limit) {
            this.id = id;
            this.code = 1 + (int)(id % 65534);
            this.argument = value;
            this.limit = limit;
        }
    }

    private static final class Events {
        final ArrayDeque<Integer> values = new ArrayDeque<>();
        boolean overflow;

        void add(int state) {
            if (values.size() == LIMIT) {
                values.removeFirst();
                overflow = true;
            }
            values.addLast(state);
        }

        int next() {
            if (overflow) {
                overflow = false;
                return OVERFLOW;
            }
            return values.isEmpty() ? 0 : values.removeFirst();
        }
    }

    private static final Map<Long, Request> requests = new HashMap<>();
    private static final Map<Long, Events> listeners = new HashMap<>();
    private static long next = 1;
    private static Request pending;
    private static Port activity;
    private static int state;

    private MobileHost() {}

    static synchronized void attach(Port port) {
        if (activity != null) lifecycle(activity, DESTROYED);
        activity = port;
        lifecycle(port, CREATED);
    }

    // A callback from an older Activity must not retire its replacement.
    static synchronized void lifecycle(Port port, int value) {
        if (activity != port || value == state) return;
        state = value;
        for (Events events : listeners.values()) events.add(state);
        if (state == DESTROYED) {
            if (pending != null) finish(pending, CANCELLED, null);
            activity = null;
        } else if (state == ACTIVE && pending != null && !pending.sent) {
            port.enqueue(pending);
        }
    }

    static synchronized boolean start(Port owner, Request request) {
        if (activity != owner || pending != request || state != ACTIVE || request.sent) return false;
        request.sent = true;
        return true;
    }

    static synchronized Request match(Port owner, int code, boolean permission) {
        return activity == owner && pending != null && pending.sent && pending.code == code
                && (pending.limit == 0) == permission ? pending : null;
    }

    static synchronized boolean finish(Request request, int status, File file) {
        if (request != pending || request == null) return false;
        request.status = status;
        request.file = file;
        pending = null;
        return true;
    }

    private static synchronized boolean current(Request request) {
        return request == pending;
    }

    // The caller owns the stream until this function takes it. The provider name
    // never becomes a path. Publish only a complete, closed private copy.
    static void copy(Request request, File cache, InputStream source) {
        File file = null;
        int result = FAILED;
        try (InputStream input = source) {
            if (cache == null || input == null || !current(request)) return;
            file = File.createTempFile("xl-picked-", ".bin", cache);
            try (FileOutputStream output = new FileOutputStream(file)) {
                long remaining = request.limit;
                byte[] buffer = new byte[16384];
                while (current(request)) {
                    int n = input.read(buffer);
                    if (n < 0) { result = SELECTED; break; }
                    if (n == 0) break;
                    if (n > remaining) { result = TOO_LARGE; break; }
                    output.write(buffer, 0, n);
                    remaining -= n;
                }
            }
        } catch (IOException | RuntimeException error) {
            result = FAILED;
        } finally {
            boolean accepted = finish(request, result, result == SELECTED ? file : null);
            if (file != null && (!accepted || result != SELECTED)) file.delete();
        }
    }

    private static long begin(String argument, long limit) {
        if (activity == null || pending != null || requests.size() >= LIMIT) return 0;
        Request request = new Request(next++, argument, limit);
        requests.put(request.id, request);
        pending = request;
        if (state == ACTIVE) activity.enqueue(request);
        return request.id;
    }

    // JNI ABI 1. UI operations are posted, never waited for by the calling thread.
    static synchronized long command(int op, long value, byte[] payload) {
        String argument = payload == null ? "" : new String(payload, StandardCharsets.UTF_8);
        switch (op) {
        case 1:
            return activity != null ? 1 : 0;
        case 2:
            if (!argument.matches("android\\.permission\\.[A-Z_0-9]+")) return 0;
            return begin(argument, 0);
        case 3:
            if (value < 1 || value > MAX_BYTES ||
                    !argument.matches("(?:\\*|[a-zA-Z0-9.+_-]+)/(?:\\*|[a-zA-Z0-9.+_-]+)") ||
                    (argument.startsWith("*/") && !argument.equals("*/*"))) return 0;
            return begin(argument, value);
        case 4:
            Request request = requests.get(value);
            return request == null ? 0 : request.status;
        case 5:
            Request done = requests.get(value);
            if (done == null || done == pending) return 0;
            if (done.file != null && !done.file.delete() && done.file.exists()) return 0;
            requests.remove(value);
            return 1;
        case 6:
            if (activity == null || listeners.size() >= LIMIT) return 0;
            Events events = new Events();
            events.add(state);
            long id = next++;
            listeners.put(id, events);
            return id;
        case 7:
            Events listener = listeners.get(value);
            return listener == null ? 0 : listener.next();
        case 8:
            return listeners.remove(value) == null ? 0 : 1;
        case 9:
            return activity != null && activity.asset(argument) ? 1 : 0;
        case 10:
            return pending != null && pending.id == value && finish(pending, CANCELLED, null) ? 1 : 0;
        default:
            return 0;
        }
    }

    static synchronized byte[] path(long id) {
        Request request = requests.get(id);
        if (request == null || request.file == null) return null;
        return request.file.getAbsolutePath().getBytes(StandardCharsets.UTF_8);
    }
}
