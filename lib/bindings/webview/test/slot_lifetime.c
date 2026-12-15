/* Compile against the binding source and pinned header. Capture the exact
 * callbacks given to the engine so late delivery is deterministic. */
#include <assert.h>
#include <stdlib.h>
#include <string.h>

static int out_of_memory;
static void *allocate(size_t n, size_t size)
{
    return out_of_memory ? NULL : calloc(n, size);
}

#define calloc allocate
#define webview_bind test_bind
#define webview_unbind test_unbind
#define webview_dispatch test_dispatch
#define webview_destroy test_destroy
#define webview_terminate test_terminate
#define webview_return test_return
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

static char instance;
static unsigned holds, drops, calls, rejects, stops;
static int refuse, run_status, unbind_status, dispatch_status;
static void (*request_callback)(const char *, const char *, void *);
static void (*action_callback)(webview_t, void *);
static void *request_token, *action_token;

webview_error_t test_bind(webview_t w, const char *name,
                          void (*fn)(const char *, const char *, void *), void *token)
{
    assert(w == &instance && strcmp(name, "host") == 0);
    request_callback = fn;
    request_token = token;
    return WEBVIEW_ERROR_OK;
}

webview_error_t test_dispatch(webview_t w, void (*fn)(webview_t, void *), void *token)
{
    assert(w == &instance);
    action_callback = fn;
    action_token = token;
    return dispatch_status;
}

webview_error_t test_unbind(webview_t w, const char *name)
{
    assert(w == &instance && strcmp(name, "host") == 0);
    return unbind_status;
}

webview_error_t test_terminate(webview_t w)
{
    assert(w == &instance);
    ++stops;
    return WEBVIEW_ERROR_OK;
}

webview_error_t test_return(webview_t w, const char *id, int status, const char *json)
{
    assert(w == &instance && !strcmp(id, "id") && status != 0 && !strcmp(json, "null"));
    ++rejects;
    return WEBVIEW_ERROR_OK;
}

webview_error_t test_run(webview_t w)
{
    assert(w == &instance);
    return run_status;
}

webview_error_t test_destroy(webview_t w)
{
    assert(w == &instance);
    if (action_token) action_callback(w, action_token);
    return WEBVIEW_ERROR_OK;
}

static bool hold(const void *p)
{
    assert(p == &instance);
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
    assert(rejects == 1 && stops == 1 && !calls && holds == 1 && !drops);
    refuse = 0;
    void *old = request_token;
    request_callback("id", "[]", old);
    assert(calls == 1 && holds == drops && !slots);
    assert(!xl_webview_bind(w, "host", handler, w, &owner));
    request_callback("id", "[]", old);
    assert(calls == 1 && holds == drops + 1);
    assert(!xl_webview_unbind(w, "host"));

    unbind_status = WEBVIEW_ERROR_UNSPECIFIED;
    assert(xl_webview_run_binding(w, "host", handler, w) == unbind_status);
    request_callback("id", "[]", request_token);
    run_status = WEBVIEW_ERROR_CANCELED;
    assert(xl_webview_run_binding(w, "host", handler, w) == run_status);
    request_callback("id", "[]", request_token);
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
    return 0;
}
