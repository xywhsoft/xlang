/* Compile against the binding source and pinned header. Capture the exact
 * callbacks given to the engine so late delivery is deterministic. */
#include <assert.h>
#include <stdatomic.h>
#ifndef _WIN32
#include <sched.h>
#endif
#include <stdlib.h>
#include <string.h>

static int out_of_memory;
static void *allocate(size_t n, size_t size)
{
    return out_of_memory ? NULL : calloc(n, size);
}

#define calloc allocate
#define webview_get_window test_get_window
#define webview_init test_init
#define webview_bind test_bind
#define webview_unbind test_unbind
#define webview_dispatch test_dispatch
#define webview_destroy test_destroy
#define webview_terminate test_terminate
#define webview_eval test_eval
#define webview_run test_run
#include "webview_binding.c"
#undef calloc

_Static_assert(WEBVIEW_VERSION_MAJOR == 0 && WEBVIEW_VERSION_MINOR == 12 &&
               WEBVIEW_VERSION_PATCH == 0, "WebView SDK version");
_Static_assert(WEBVIEW_HINT_NONE == 0 && WEBVIEW_HINT_MIN == 1 &&
               WEBVIEW_HINT_MAX == 2 && WEBVIEW_HINT_FIXED == 3, "size hints");
_Static_assert(WEBVIEW_NATIVE_HANDLE_KIND_UI_WINDOW == 0 &&
               WEBVIEW_NATIVE_HANDLE_KIND_UI_WIDGET == 1 &&
               WEBVIEW_NATIVE_HANDLE_KIND_BROWSER_CONTROLLER == 2, "native handles");
_Static_assert(WEBVIEW_ERROR_MISSING_DEPENDENCY == -5 && WEBVIEW_ERROR_CANCELED == -4 &&
               WEBVIEW_ERROR_INVALID_STATE == -3 && WEBVIEW_ERROR_INVALID_ARGUMENT == -2 &&
               WEBVIEW_ERROR_UNSPECIFIED == -1 && WEBVIEW_ERROR_OK == 0 &&
               WEBVIEW_ERROR_DUPLICATE == 1 && WEBVIEW_ERROR_NOT_FOUND == 2, "status codes");
_Static_assert(WEBVIEW_FAILED(-1) && WEBVIEW_SUCCEEDED(0) && WEBVIEW_SUCCEEDED(1), "status macros");

static atomic_int submission;

static void yield_to_worker(void)
{
#ifdef _WIN32
    Sleep(1);
#else
    sched_yield();
#endif
}

static char instance;
static int native_closed, close_while_binding;

void *test_get_window(webview_t w)
{
    return native_closed ? NULL : w;
}
static unsigned holds, drops, calls, rejects, stops;
static int pump_sibling, unbind_in_hold;
static int refuse, bind_status, run_status, unbind_status, dispatch_status;
static unsigned runs, removals;
static void (*request_callback)(const char *, const char *, void *);
static void (*action_callback)(webview_t, void *);
static void *request_token, *action_token;
static void *reposts[2];
static unsigned repost_count;
static int track_reposts;

static struct webview_session *script_session;
static unsigned nested_checks;
static char sibling_view;
static void during_install(webview_t w);

webview_error_t test_init(webview_t w, const char *js)
{
    assert(js && (w == &instance || w == &sibling_view));
    if (w == &instance) during_install(w);
    return WEBVIEW_ERROR_OK;
}

webview_error_t test_bind(webview_t w, const char *name,
                          void (*fn)(const char *, const char *, void *), void *token)
{
    assert(w == &instance && strcmp(name, "host") == 0);
    during_install(w);
    request_callback = fn;
    request_token = token;
    if (close_while_binding) native_closed = 1;
    return bind_status;
}

webview_error_t test_dispatch(webview_t w, void (*fn)(webview_t, void *), void *token)
{
    assert(w == &instance);
    action_callback = fn;
    action_token = token;
    if (track_reposts) {
        assert(repost_count < 2);
        reposts[repost_count++] = token;
    }
    if (atomic_load(&submission) == 1) {
        atomic_store(&submission, 2);
        while (atomic_load(&submission) == 2) yield_to_worker();
    }
    return dispatch_status;
}

webview_error_t test_unbind(webview_t w, const char *name)
{
    assert(w == &instance && strcmp(name, "host") == 0);
    during_install(w);
    ++removals;
    return unbind_status;
}

webview_error_t test_terminate(webview_t w)
{
    assert(w == &instance);
    ++stops;
    return WEBVIEW_ERROR_OK;
}

static const char *expected_reply;
static unsigned replies;

webview_error_t test_eval(webview_t w, const char *script)
{
    assert(w == &instance && !native_closed && in_callback(w));
    if (expected_reply) {
        assert(!strcmp(script, expected_reply));
        ++replies;
    } else {
        assert(!strcmp(script, "window.__webview__.onReply(\"id\", 1, \"null\");"));
        ++rejects;
    }
    return WEBVIEW_ERROR_OK;
}

webview_error_t test_run(webview_t w)
{
    static char sibling;
    ++runs;
    assert(!native_closed && w == &instance && active_loop == w);
    assert(xl_webview_run(&sibling) == WEBVIEW_ERROR_INVALID_STATE);
    assert(xl_webview_destroy(w) == WEBVIEW_ERROR_INVALID_STATE);
    if (pump_sibling) {
        out_of_memory = 1;
        assert(xl_webview_stop(NULL) == WEBVIEW_ERROR_INVALID_ARGUMENT);
        assert(!xl_webview_stop(&sibling));
        out_of_memory = 0;
    }
    return run_status;
}

static unsigned destroys;
static int destroy_status, drain_on_failure;
webview_error_t test_destroy(webview_t w)
{
    assert(w == &instance);
    if (destroy_status) {
        if (drain_on_failure) {
            request_callback("id", "[]", request_token);
            action_callback(w, action_token);
        }
        return destroy_status;
    }
    ++destroys;
    if (action_token) action_callback(w, action_token);
    return WEBVIEW_ERROR_OK;
}

static bool hold(const void *p)
{
    assert(p == &instance);
    if (unbind_in_hold) {
        unbind_in_hold = 0;
        assert(!xl_webview_unbind(&instance, "host"));
        // The slot stays alive while Hold may still need its user pointer.
        assert(!slots && holds == drops + 1);
    }
    if (refuse) return false;
    ++holds;
    return true;
}

static bool drop(const void *p)
{
    assert(p == &instance && drops < holds);
    ++drops;
    return true;
}

static int action(void *user)
{
    assert(user == &instance);
    assert(xl_webview_destroy(user) == WEBVIEW_ERROR_INVALID_STATE);
    assert(xl_webview_run(user) == WEBVIEW_ERROR_INVALID_STATE);
    ++calls;
    return 0;
}

static int handler(void *request, void *user)
{
    assert(!strcmp(xl_webview_id(request), "id") && !strcmp(xl_webview_json(request), "[]"));
    assert(xl_webview_unbind(user, "host") == WEBVIEW_ERROR_OK);
    assert(holds == drops + 1);
    return action(user);
}

// Pause the native enqueue between the worker's admission and its return.
// No sleep-based ordering is needed. The test runner bounds the process.
static void submit_from_worker(struct webview_session *session)
{
    xl_webview_callback_owner owner = {.Hold = hold, .Drop = drop};
    assert(!xl_webview_session_window(session));
    assert(xl_webview_session_close(session, 1) == WEBVIEW_ERROR_INVALID_STATE);
    assert(!xl_webview_session_dispatch(session, action, &instance, &owner));
}

#ifdef _WIN32
static DWORD WINAPI worker(void *session)
{
    submit_from_worker(session);
    return 0;
}
#else
static void *worker(void *session)
{
    submit_from_worker(session);
    return NULL;
}
#endif

static void test_session_close(void)
{
    out_of_memory = 1;
    assert(!session_allocate());
    assert(!session_allocate());
    out_of_memory = 0;
    struct webview_session *session = session_allocate();
    assert(session);
    session->window = &instance;
    const unsigned initial_holds = holds, initial_drops = drops, initial_calls = calls;
    xl_webview_callback_owner owner = {.Hold = hold, .Drop = drop};
    atomic_store(&submission, 1);
#ifdef _WIN32
    HANDLE thread = CreateThread(NULL, 0, worker, session, 0, NULL);
    assert(thread);
#else
    pthread_t thread;
    assert(!pthread_create(&thread, NULL, worker, session));
#endif
    while (atomic_load(&submission) != 2) yield_to_worker();
    assert(xl_webview_session_close(session, 0) == WEBVIEW_ERROR_INVALID_STATE);
    assert(xl_webview_session_window(session) == &instance);
    assert(holds == initial_holds + 1 && drops == initial_drops);
    atomic_store(&submission, 3);
#ifdef _WIN32
    assert(WaitForSingleObject(thread, 10000) == WAIT_OBJECT_0);
    CloseHandle(thread);
#else
    assert(!pthread_join(thread, NULL));
#endif
    atomic_store(&submission, 0);
    void *late = action_token;
    assert(!xl_webview_session_close(session, 0));
    assert(!xl_webview_session_window(session) && !slots);
    assert(holds == initial_holds + 1 && drops == initial_drops + 1);
    assert(xl_webview_session_close(session, 0) == WEBVIEW_ERROR_INVALID_STATE);
    assert(!xl_webview_session_close(session, 1));
    // A new window at the same native address cannot accept a stale dispatch.
    struct webview_session *replacement = session_allocate();
    assert(replacement);
    replacement->window = &instance;
    assert(xl_webview_session_dispatch(session, action, &instance, &owner) == WEBVIEW_ERROR_INVALID_STATE);
    assert(xl_webview_session_stop(session) == WEBVIEW_ERROR_INVALID_STATE);
    assert(xl_webview_session_return(session, "id", 1, "null") == WEBVIEW_ERROR_INVALID_STATE);
    assert(!xl_webview_session_dispatch(replacement, action, &instance, &owner));
    action_callback(&instance, late);
    assert(calls == initial_calls);
    action_callback(&instance, action_token);
    assert(calls == initial_calls + 1 && holds == drops);
    xl_webview_session_drop(session);
    xl_webview_session_drop(replacement);
}

#ifdef _WIN32
static DWORD WINAPI drop_window(void *session)
#else
static void *drop_window(void *session)
#endif
{
    assert(!session_owner(session));
    xl_webview_session_drop(session);
    assert(!xl_webview_collect());
    return 0;
}

static void test_session_reap(void)
{
    unsigned before = destroys;
    action_token = NULL;
    for (int fail = 0; fail < 2; ++fail) {
        struct webview_session *s = session_allocate();
        assert(s);
        s->window = &instance;
        dispatch_status = fail ? WEBVIEW_ERROR_CANCELED : WEBVIEW_ERROR_OK;
        atomic_store(&submission, 1);
        out_of_memory = 1;
#ifdef _WIN32
        HANDLE th = CreateThread(NULL, 0, drop_window, s, 0, NULL);
        assert(th);
#else
        pthread_t th;
        assert(!pthread_create(&th, NULL, drop_window, s));
#endif
        while (atomic_load(&submission) != 2) yield_to_worker();
        // Collection racing dispatch must leave the session pinned.
        assert(deferred == s && !xl_webview_collect() && destroys == before);
        atomic_store(&submission, 3);
#ifdef _WIN32
        assert(WaitForSingleObject(th, 10000) == WAIT_OBJECT_0);
        CloseHandle(th);
#else
        assert(!pthread_join(th, NULL));
#endif
        out_of_memory = 0;
        assert(!action_token && action_callback);
        active_loop = &instance;
        assert(!xl_webview_collect() && deferred == s);
        active_loop = NULL;
        if (fail) {
            destroy_status = WEBVIEW_ERROR_UNSPECIFIED;
            assert(!xl_webview_collect() && deferred == s);
            destroy_status = 0;
            assert(xl_webview_collect() == 1);
        } else {
            action_callback(&instance, NULL);
        }
        before++;
        assert(destroys == before && !deferred);
        // A late notification owns no pointer into the old session.
        struct webview_session *replacement = session_allocate();
        assert(replacement);
        replacement->window = &instance;
        action_callback(&instance, NULL);
        assert(destroys == before && !xl_webview_collect());
        assert(xl_webview_session_window(replacement) == &instance);
        xl_webview_session_drop(replacement);
        before++;
        assert(destroys == before);
    }
    dispatch_status = WEBVIEW_ERROR_OK;
    atomic_store(&submission, 0);
    action_callback = NULL;
}

static int retained_handler(void *request, void *user)
{
    assert(!strcmp(xl_webview_id(request), "id"));
    assert(!slots && holds == drops + 1);
    return action(user);
}

// Model a direct call from a sibling's request while WebView2 waits for a
// script update. A queued dispatch would be deferred by script_depth.
static void during_install(webview_t w)
{
    if (!script_session) return;
    struct webview_session *s = script_session;
    script_session = NULL;
    struct invocation scope = {invocations, &sibling_view};
    invocations = &scope;
    xl_webview_callback_owner owner = {.Hold = hold, .Drop = drop};
    unsigned before = holds;
    assert(xl_webview_session_close(s, 0) == WEBVIEW_ERROR_INVALID_STATE);
    assert(xl_webview_destroy(w) == WEBVIEW_ERROR_INVALID_STATE);
    assert(xl_webview_init(w, "recursive") == WEBVIEW_ERROR_INVALID_STATE);
    assert(xl_webview_bind(w, "host", handler, w, &owner) == WEBVIEW_ERROR_INVALID_STATE);
    assert(xl_webview_unbind(w, "host") == WEBVIEW_ERROR_INVALID_STATE);
    assert(holds == before && xl_webview_session_window(s) == w);
    assert(!xl_webview_init(&sibling_view, "independent"));
    assert(xl_webview_init(w, "still busy") == WEBVIEW_ERROR_INVALID_STATE);
    invocations = scope.previous;
    script_session = s;
    ++nested_checks;
}

static void test_script_reentry(void)
{
    struct webview_session *s = session_allocate();
    assert(s);
    s->window = &instance;
    script_session = s;
    xl_webview_callback_owner owner = {.Hold = hold, .Drop = drop};
    assert(!xl_webview_init(s->window, "first"));
    assert(!xl_webview_bind(s->window, "host", handler, s->window, &owner));
    unbind_status = WEBVIEW_ERROR_UNSPECIFIED;
    assert(xl_webview_unbind(s->window, "host") == unbind_status);
    assert(slots && holds == drops + 1);
    unbind_status = WEBVIEW_ERROR_OK;
    assert(!xl_webview_unbind(s->window, "host"));
    assert(!slots && holds == drops && !script_depth && nested_checks == 4);
    script_session = NULL;
    assert(!xl_webview_session_close(s, 0));
    xl_webview_session_drop(s);
}

static void test_reentrant_owner(void)
{
    xl_webview_callback_owner owner = {.Hold = hold, .Drop = drop};
    unbind_status = WEBVIEW_ERROR_OK;
    for (int fail = 0; fail < 2; ++fail) {
        unsigned called = calls, rejected = rejects, stopped = stops;
        assert(!xl_webview_bind(&instance, "host", retained_handler, &instance, &owner));
        void *old = request_token;
        unbind_in_hold = 1;
        refuse = fail;
        request_callback("id", "[]", old);
        if (fail) action_callback(&instance, action_token);
        refuse = 0;
        assert(!unbind_in_hold && !slots && holds == drops && !invocations);
        assert(calls == called + !fail && rejects == rejected + fail && stops == stopped + fail);
        request_callback("id", "[]", old);
        assert(calls == called + !fail && rejects == rejected + fail && stops == stopped + fail);
    }
}

static int second_action(void *user)
{
    assert(user == &instance);
    calls += 10;
    return 0;
}

// Simulate both an immediate failure and one after a nested event pump.
// The backend still owns the original tokens when close is retried.
static void test_failed_close(void)
{
    webview_t w = &instance;
    xl_webview_callback_owner owner = {.Hold = hold, .Drop = drop};
    for (int drain = 0; drain < 2; ++drain) {
        unsigned initial = calls, before = destroys;
        struct webview_session *s = session_allocate();
        assert(s && !slots && holds == drops);
        s->window = w;
        assert(!xl_webview_bind(w, "host", handler, w, &owner));
        assert(!xl_webview_session_dispatch(s, action, w, &owner));
        void *first = action_token;
        assert(!xl_webview_session_dispatch(s, second_action, w, &owner));
        void *second = action_token;

        destroy_status = WEBVIEW_ERROR_CANCELED;
        drain_on_failure = drain;
        out_of_memory = 1;
        assert(xl_webview_session_close(s, 0) == WEBVIEW_ERROR_CANCELED);
        out_of_memory = drain_on_failure = destroy_status = 0;
        assert(xl_webview_session_window(s) == w && destroys == before);
        assert(calls == initial && holds == drops + 3 - drain);
        action_callback(w, first);
        action_callback(w, second);
        action_callback(w, first);
        request_callback("id", "[]", request_token);
        assert(calls == initial + 2 + (drain ? 0 : 10));
        assert(!slots && holds == drops);

        assert(!xl_webview_bind(w, "host", handler, w, &owner));
        assert(!xl_webview_session_dispatch(s, action, w, &owner));
        assert(!xl_webview_session_close(s, 0) && destroys == before + 1);
        action_callback(w, action_token);
        request_callback("id", "[]", request_token);
        assert(calls == initial + 2 + (drain ? 0 : 10));
        assert(!slots && holds == drops && !xl_webview_session_window(s));
        xl_webview_session_drop(s);
    }
}

static void test_deferred_actions(void)
{
    webview_t w = &instance;
    unsigned initial = calls;
    xl_webview_callback_owner owner = {.Hold = hold, .Drop = drop};
    assert(!slots && !script_depth && !pending_head && !pending_tail);
    script_depth = 2;
    assert(!xl_webview_dispatch(w, action, w, &owner));
    void *first = action_token;
    action_callback(w, first);
    assert(!xl_webview_dispatch(w, second_action, w, &owner));
    void *second = action_token;
    action_callback(w, second);
    assert(!slots && calls == initial && holds == drops + 2);
    track_reposts = 1;
    finish_script();
    assert(!repost_count);
    finish_script();
    track_reposts = 0;
    assert(repost_count == 2 && !pending_head && !pending_tail);
    action_callback(w, first);
    action_callback(w, second);
    assert(calls == initial);
    action_callback(w, reposts[0]);
    assert(calls == initial + 1);
    action_callback(w, reposts[1]);
    assert(calls == initial + 11 && holds == drops && !slots);

    ++script_depth;
    assert(!xl_webview_dispatch(w, action, w, &owner));
    action_callback(w, action_token);
    dispatch_status = WEBVIEW_ERROR_CANCELED;
    finish_script();
    dispatch_status = WEBVIEW_ERROR_OK;
    assert(!pending_head && !pending_tail && !slots && holds == drops);

    ++script_depth;
    assert(!xl_webview_dispatch(w, action, w, &owner));
    action_callback(w, action_token);
    // A dispatch held by a script installation has no native message
    // until finish_script. Keep it on failure and repost it exactly once.
    destroy_status = WEBVIEW_ERROR_CANCELED;
    assert(xl_webview_destroy(w) == WEBVIEW_ERROR_CANCELED);
    destroy_status = WEBVIEW_ERROR_OK;
    assert(pending_head && pending_tail && !slots && holds == drops + 1);
    finish_script();
    action_callback(w, action_token);
    action_callback(w, action_token);
    assert(!pending_head && !pending_tail && !slots && holds == drops);
    ++initial;
    assert(calls == initial + 11);

    ++script_depth;
    assert(!xl_webview_dispatch(w, action, w, &owner));
    action_callback(w, action_token);
    assert(!xl_webview_destroy(w));
    finish_script();
    assert(!pending_head && !pending_tail && !slots && holds == drops);
    assert(calls == initial + 11 && !script_depth);
}

static void test_replies(void)
{
    webview_t w = &instance;
    assert(!slots && !replies);
    assert(xl_webview_post_reply(w, NULL, 0, "") == WEBVIEW_ERROR_INVALID_ARGUMENT);
    assert(xl_webview_post_reply(w, "id", 0, NULL) == WEBVIEW_ERROR_INVALID_ARGUMENT);
    out_of_memory = 1;
    assert(xl_webview_post_reply(w, "id", 0, "") == WEBVIEW_ERROR_UNSPECIFIED);
    out_of_memory = 0;
    dispatch_status = WEBVIEW_ERROR_CANCELED;
    assert(xl_webview_post_reply(w, "id", 0, "") == dispatch_status);
    dispatch_status = WEBVIEW_ERROR_OK;
    action_callback(w, action_token);
    assert(!slots && !replies);

    struct webview_session *s = session_allocate();
    assert(s);
    s->window = w;
    char key[] = "x\"\\\n";
    char value[] = "\t\"A\\\"B\"\r";
    expected_reply = "window.__webview__.onReply(\"x\\\"\\\\\\u000a\", -2147483648, "
                     "\"\\u0009\\\"A\\\\\\\"B\\\"\\u000d\");";
    assert(!xl_webview_session_return(s, key, INT32_MIN, value));
    key[0] = value[0] = '\0';
    void *old = action_token;
    action_callback(w, old);
    action_callback(w, old);
    assert(replies == 1 && !slots && !s->users);

    expected_reply = "window.__webview__.onReply(\"\", 0, undefined);";
    ++script_depth;
    assert(!xl_webview_session_return(s, "", 0, ""));
    action_callback(w, action_token);
    assert(!slots && pending_head && replies == 1);
    finish_script();
    action_callback(w, action_token);
    assert(replies == 2 && !pending_head && !slots);

    assert(!xl_webview_session_return(s, "", 0, ""));
    native_closed = 1;
    action_callback(w, action_token);
    native_closed = 0;
    assert(!slots && replies == 2);
    assert(!xl_webview_session_return(s, "", 0, ""));
    old = action_token;
    assert(!xl_webview_session_close(s, 0));
    xl_webview_session_drop(s);
    assert(!xl_webview_post_reply(w, "", 0, ""));
    action_callback(w, old);
    assert(replies == 2 && slots);
    action_callback(w, action_token);
    assert(replies == 3 && !slots);
    expected_reply = NULL;
}

static int allocation_detail(void *detail, void *user)
{
    assert(xl_webview_detail_code(detail) == WEBVIEW_ERROR_UNSPECIFIED);
    assert(!strcmp(xl_webview_detail_message(detail), "Unable to allocate WebView session"));
    ++*(unsigned *)user;
    return -1;
}

static void test_admission_failures(void)
{
    webview_t w = &instance;
    const xl_webview_callback_owner owner = {.Hold = hold, .Drop = drop};
    unsigned reported = 0;
    out_of_memory = 1;
    assert(!xl_webview_session_create(0, NULL));
    assert(!xl_webview_session_create_detailed(0, NULL, allocation_detail, &reported));
    assert(!xl_webview_session_create_detailed(0, NULL, NULL, NULL));
    assert(reported == 1);
    out_of_memory = 0;

    struct webview_session *s = session_allocate();
    assert(s && !slots && holds == drops && !script_depth);
    s->window = w;
    unsigned initial = holds;
    void *previous = action_token;
    out_of_memory = 1;
    assert(xl_webview_session_dispatch(s, action, w, &owner) == WEBVIEW_ERROR_UNSPECIFIED);
    assert(xl_webview_session_return(s, "id", 0, "null") == WEBVIEW_ERROR_UNSPECIFIED);
    assert(xl_webview_session_stop(s) == WEBVIEW_ERROR_UNSPECIFIED);
    out_of_memory = 0;
    assert(!s->users && !slots && holds == initial && action_token == previous);

    refuse = 1;
    assert(xl_webview_bind(w, "host", handler, w, &owner) == WEBVIEW_ERROR_UNSPECIFIED);
    assert(xl_webview_session_dispatch(s, action, w, &owner) == WEBVIEW_ERROR_UNSPECIFIED);
    refuse = 0;
    assert(!s->users && !slots && !script_depth && !installations && holds == initial);

    // Deliver the last representable token once. Failed publication after
    // wrap must release its closure without taking the previous message.
    next_token = UINTPTR_MAX;
    assert(!xl_webview_session_dispatch(s, action, w, &owner));
    void *last = action_token;
    assert((uintptr_t)last == UINTPTR_MAX && !next_token && holds == initial + 1);
    assert(xl_webview_session_dispatch(s, action, w, &owner) == WEBVIEW_ERROR_UNSPECIFIED);
    assert(xl_webview_bind(w, "host", handler, w, &owner) == WEBVIEW_ERROR_UNSPECIFIED);
    assert(xl_webview_session_return(s, "id", 0, "null") == WEBVIEW_ERROR_UNSPECIFIED);
    assert(holds == initial + 3 && holds == drops + 1 && action_token == last);
    unsigned before = calls;
    action_callback(w, last);
    action_callback(w, last);
    assert(calls == before + 1 && !slots && !s->users && holds == drops);
    assert(!xl_webview_session_close(s, 0));
    xl_webview_session_drop(s);
}

int main(void)
{
    const webview_version_info_t *version = webview_version();
    assert(version && !strcmp(WEBVIEW_VERSION_NUMBER, version->version_number));
    assert(!strcmp(WEBVIEW_VERSION_PRE_RELEASE, version->pre_release));
    assert(!strcmp(WEBVIEW_VERSION_BUILD_METADATA, version->build_metadata));
    void *w = &instance;
    xl_webview_callback_owner owner = {.Hold = hold, .Drop = drop};
    out_of_memory = 1;
    assert(xl_webview_bind(w, "host", handler, w, &owner) == WEBVIEW_ERROR_UNSPECIFIED);
    assert(xl_webview_dispatch(w, action, w, &owner) == WEBVIEW_ERROR_UNSPECIFIED);
    assert(!holds && !drops && !slots && !request_token && !action_token);
    out_of_memory = 0;

    assert(!xl_webview_bind(w, "host", handler, w, &owner));
    refuse = 1;
    request_callback("id", "[]", request_token);
    action_callback(w, action_token);
    assert(rejects == 1 && stops == 1 && !calls && holds == 1 && !drops);
    refuse = 0;
    void *old = request_token;
    request_callback("id", "[]", old);
    assert(calls == 1 && holds == drops && !slots);
    assert(!xl_webview_bind(w, "host", handler, w, &owner));
    request_callback("id", "[]", old);
    assert(calls == 1 && holds == drops + 1);
    assert(!xl_webview_unbind(w, "host"));

    // Failed installs must not run the pump or unbind a prior owner.
    // Retained request tokens cannot reach the borrowed stack callback.
    unsigned before_run = runs, before_remove = removals;
    const int errors[] = {WEBVIEW_ERROR_DUPLICATE, WEBVIEW_ERROR_UNSPECIFIED};
    for (unsigned i = 0; i < sizeof(errors) / sizeof(errors[0]); ++i) {
        bind_status = errors[i];
        assert(xl_webview_run_binding(w, "host", handler, w) == bind_status);
        request_callback("id", "[]", request_token);
        assert(runs == before_run && removals == before_remove);
        assert(!slots && calls == 1 && !active_loop && !installations);
    }
    bind_status = WEBVIEW_ERROR_OK;
    unbind_status = WEBVIEW_ERROR_UNSPECIFIED;
    assert(xl_webview_run_binding(w, "host", handler, w) == unbind_status);
    request_callback("id", "[]", request_token);
    run_status = WEBVIEW_ERROR_CANCELED;
    assert(xl_webview_run_binding(w, "host", handler, w) == run_status);
    request_callback("id", "[]", request_token);
    assert(runs == before_run + 2 && removals == before_remove + 2);
    puts("WebView scoped bind, run and unbind status precedence ok");
    assert(!slots && calls == 1);

    dispatch_status = WEBVIEW_ERROR_CANCELED;
    assert(xl_webview_dispatch(w, action, w, &owner) == dispatch_status);
    action_callback(w, action_token);
    assert(!slots && holds == drops && calls == 1);
    dispatch_status = WEBVIEW_ERROR_OK;
    assert(!xl_webview_dispatch(w, action, w, &owner));
    old = action_token;
    assert(!xl_webview_destroy(w));
    assert(!slots && holds == drops && calls == 1);
    assert(!xl_webview_dispatch(w, action, w, &owner));
    action_callback(w, old);
    action_callback(w, action_token);
    action_callback(w, action_token);
    assert(calls == 2 && holds == drops && !slots && rejects == 1 && stops == 1);
    test_session_close();
    test_session_reap();

    // Already queued callbacks must release their owner even when the
    // native top-level is gone and the C++ session has not been closed.
    unsigned initial = calls;
    struct webview_session *gone = session_allocate();
    assert(gone);
    gone->window = w;
    assert(!xl_webview_bind(w, "host", handler, w, &owner));
    assert(!xl_webview_session_dispatch(gone, action, w, &owner));
    native_closed = 1;
    request_callback("id", "[]", request_token);
    action_callback(w, action_token);
    assert(calls == initial && holds == drops + 1);
    assert(!xl_webview_session_window(gone));
    assert(xl_webview_session_dispatch(gone, action, w, &owner) == WEBVIEW_ERROR_INVALID_STATE);
    assert(xl_webview_session_return(gone, "id", 0, "null") == WEBVIEW_ERROR_INVALID_STATE);
    assert(!xl_webview_session_close(gone, 0));
    assert(calls == initial && holds == drops && !slots);
    xl_webview_session_drop(gone);
    native_closed = 0;

    close_while_binding = 1;
    assert(!xl_webview_run_binding(w, "host", handler, w));
    assert(native_closed && !slots && !active_loop);
    request_callback("id", "[]", request_token);
    assert(calls == initial);
    native_closed = close_while_binding = 0;
    unsigned before = stops;
    run_status = WEBVIEW_ERROR_OK;
    pump_sibling = 1;
    assert(!xl_webview_run(w));
    assert(stops == before + 1 && !active_loop);
    test_reentrant_owner();
    test_failed_close();
    test_deferred_actions();
    puts("WebView failed close, dispatch drain and retry ok");
    test_script_reentry();
    puts("WebView nested script installation guards ok");
    test_replies();
    test_admission_failures();
    puts("WebView allocation, hold refusal and last dispatch token ok");
    return 0;
}
