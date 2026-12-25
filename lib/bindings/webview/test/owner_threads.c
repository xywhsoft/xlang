/* Two real threads, each with a deterministic substitute for the native
 * queue. No GUI is needed, and neither simulated loop runs on the other. */
#ifndef _WIN32
#include <sched.h>
#endif
#define webview_dispatch queue_post
#define webview_destroy queue_destroy
#define webview_terminate queue_stop
#define webview_get_window queue_window
#define webview_run queue_run
#include "webview_binding.c"

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "owner_threads.c:%d: %s\n", __LINE__, #expr); \
    fflush(stderr); _Exit(1); \
} } while (0)

struct event {
    void (*fn)(webview_t, void *);
    void *arg;
};

struct pump {
    atomic_int phase;
    struct webview_session *session;
    struct event events[4];
    unsigned queued, stopped, destroyed, calls, held, dropped;
};

static struct pump pumps[2];
static _Thread_local struct pump *local;

/* Each queue has exactly one writer (the other thread). A phase boundary
 * publishes all writes before its owner examines or drains the queue. */
static void meet(int phase)
{
    struct pump *other = local == &pumps[0] ? &pumps[1] : &pumps[0];
    atomic_store(&local->phase, phase);
    while (atomic_load(&other->phase) < phase) {
#ifdef _WIN32
        Sleep(1);
#else
        sched_yield();
#endif
    }
}

webview_error_t queue_post(webview_t w, void (*fn)(webview_t, void *), void *arg)
{
    struct pump *p = w;
    CHECK(p != local && p->queued < 4);
    p->events[p->queued++] = (struct event){fn, arg};
    return WEBVIEW_ERROR_OK;
}

void *queue_window(webview_t w)
{
    CHECK(w == local && !local->destroyed);
    return w;
}

webview_error_t queue_stop(webview_t w)
{
    CHECK(w == local && active_loop == local);
    ++local->stopped;
    return WEBVIEW_ERROR_OK;
}

webview_error_t queue_destroy(webview_t w)
{
    CHECK(w == local && !local->destroyed && !active_loop);
    ++local->destroyed;
    return WEBVIEW_ERROR_OK;
}

static bool retain(const void *arg)
{
    struct pump *p = (struct pump *)arg;
    CHECK(p != local);
    ++p->held;
    return true;
}

static bool release(const void *arg)
{
    CHECK(arg == local);
    ++local->dropped;
    return true;
}

static int action(void *arg)
{
    CHECK(arg == local && active_loop == local && in_callback(local));
    CHECK(!xl_webview_collect());
    ++local->calls;
    return 0;
}

static void deliver(unsigned index)
{
    CHECK(index < local->queued);
    struct event event = local->events[index];
    event.fn(local, event.arg);
}

webview_error_t queue_run(webview_t w)
{
    CHECK(w == local && active_loop == local);
    struct pump *other = local == &pumps[0] ? &pumps[1] : &pumps[0];
    xl_webview_callback_owner owner = {.Hold = retain, .Drop = release};
    meet(1);
    CHECK(!xl_webview_session_window(other->session));
    CHECK(xl_webview_session_close(other->session, 1) == WEBVIEW_ERROR_INVALID_STATE);
    CHECK(!xl_webview_session_dispatch(other->session, action, other, &owner));
    CHECK(!xl_webview_session_stop(other->session));
    CHECK(!local->stopped);
    CHECK(!xl_webview_session_dispatch(other->session, action, other, &owner));
    meet(2);
    CHECK(local->queued == 3 && local->held == 2);
    deliver(0);
    CHECK(local->calls == 1 && local->dropped == 1 && !local->stopped);
    deliver(1);
    CHECK(local->stopped == 1);
    /* Release the other thread's last reference. Neither pump can reclaim
     * its own active window until webview_run returns. */
    meet(3);
    xl_webview_session_drop(other->session);
    meet(4);
    CHECK(local->queued == 4 && !xl_webview_collect() && !local->destroyed);
    return WEBVIEW_ERROR_OK;
}

static void exercise(struct pump *p)
{
    local = p;
    p->session = session_allocate();
    CHECK(p->session);
    p->session->window = p;
    CHECK(!xl_webview_run(p));
    CHECK(p->destroyed == 1 && p->dropped == p->held && !xl_webview_collect());
    deliver(2); /* canceled action */
    deliver(3); /* stale wake-up */
    CHECK(p->calls == 1 && p->stopped == 1 && p->destroyed == 1);
}

#ifdef _WIN32
static DWORD WINAPI other_thread(void *p) { exercise(p); return 0; }
#else
static void *other_thread(void *p) { exercise(p); return NULL; }
#endif

int main(void)
{
#ifdef _WIN32
    HANDLE thread = CreateThread(NULL, 0, other_thread, &pumps[1], 0, NULL);
    CHECK(thread);
    exercise(&pumps[0]);
    CHECK(WaitForSingleObject(thread, 10000) == WAIT_OBJECT_0);
    CloseHandle(thread);
#else
    pthread_t thread;
    CHECK(!pthread_create(&thread, NULL, other_thread, &pumps[1]));
    exercise(&pumps[0]);
    CHECK(!pthread_join(thread, NULL));
#endif
    CHECK(!deferred && !slots);
    puts("WebView cross-thread stop and collection ok");
    return 0;
}
