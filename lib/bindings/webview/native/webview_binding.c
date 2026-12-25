#include <webview/webview.h>
#include "../include/webview_binding_abi.h"
#include "webview_diagnostics.h"
#include <stdint.h>
#include <stdio.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

#ifdef XL_SERVICE_BUILD_DLL
#include <windows.h>
#define XL_EXPORT __declspec(dllexport)
static SRWLOCK slots_lock = SRWLOCK_INIT;
static void lock_slots(void) { AcquireSRWLockExclusive(&slots_lock); }
static void unlock_slots(void) { ReleaseSRWLockExclusive(&slots_lock); }
#else
#include <pthread.h>
#define XL_EXPORT __attribute__((visibility("default")))
static pthread_mutex_t slots_lock = PTHREAD_MUTEX_INITIALIZER;
static void lock_slots(void) { pthread_mutex_lock(&slots_lock); }
static void unlock_slots(void) { pthread_mutex_unlock(&slots_lock); }
#endif

struct slot {
    struct slot *next;
    atomic_size_t references;
    uintptr_t token;
    webview_t window;
    xl_webview_handler handler;
    xl_webview_action action;
    void *user;
    xl_webview_callback_owner owner;
    char payload[];
};

struct invocation {
    struct invocation *previous;
    webview_t window;
};

static struct slot *slots;
static uintptr_t next_token = 1;
static _Thread_local struct invocation *invocations;
/* Sibling windows on one GUI thread share an event pump. On GTK only the
 * view passed to run polls its stop flag, even when an event is for a sibling. */
static _Thread_local webview_t active_loop;

static int terminate_loop(webview_t source)
{
    return webview_terminate(active_loop ? active_loop : source);
}

static struct slot *allocate_slot(webview_t window, size_t size)
{
    if (size > SIZE_MAX - sizeof(struct slot)) return NULL;
    struct slot *slot = calloc(1, sizeof(*slot) + size);
    if (!slot) return NULL;
    atomic_init(&slot->references, 1);
    slot->window = window;
    return slot;
}

static struct slot *make_slot(webview_t window, const char *name, void *user,
                              const xl_webview_callback_owner *owner)
{
    if (!owner || !owner->Hold || !owner->Drop || !user) return NULL;
    size_t size = name ? strlen(name) + 1 : 1;
    struct slot *slot = allocate_slot(window, size);
    if (!slot) return NULL;
    if (!owner->Hold(user)) {
        free(slot);
        return NULL;
    }
    slot->user = user;
    slot->owner = *owner;
    if (name) memcpy(slot->payload, name, size);
    return slot;
}

static void release_slot(struct slot *slot)
{
    if (slot && atomic_fetch_sub_explicit(&slot->references, 1, memory_order_acq_rel) == 1) {
        slot->owner.Drop(slot->user);
        free(slot);
    }
}

static void release_slots(struct slot *slot)
{
    while (slot) {
        struct slot *next = slot->next;
        release_slot(slot);
        slot = next;
    }
}

static uintptr_t publish(struct slot *slot)
{
    lock_slots();
    uintptr_t token = next_token;
    if (token) {
        ++next_token;
        slot->token = token;
        slot->next = slots;
        slots = slot;
    }
    unlock_slots();
    return token;
}

static struct slot *take_slot(uintptr_t token)
{
    lock_slots();
    struct slot **at = &slots;
    while (*at && (*at)->token != token) at = &(*at)->next;
    struct slot *slot = *at;
    if (slot) *at = slot->next;
    unlock_slots();
    return slot;
}

static struct slot *retire_slots(webview_t window, const char *name)
{
    struct slot *retired = NULL;
    lock_slots();
    for (struct slot **at = &slots; *at;) {
        struct slot *slot = *at;
        if (slot->window == window && (!name || (slot->handler && strcmp(name, slot->payload) == 0))) {
            *at = slot->next;
            slot->next = retired;
            retired = slot;
        } else {
            at = &slot->next;
        }
    }
    unlock_slots();
    return retired;
}

XL_EXPORT void *xl_webview_create(int debug) { return webview_create(debug, NULL); }
XL_EXPORT void *xl_webview_create_with_host(int debug, void *host) { return webview_create(debug, host); }
XL_EXPORT int xl_webview_has_diagnostics(void)
{
#ifdef XL_WEBVIEW_DIAGNOSTICS
    return 1;
#else
    return 0;
#endif
}

XL_EXPORT void *xl_webview_create_detailed(int debug, void *host, xl_webview_handler report, void *user)
{
#ifdef XL_WEBVIEW_DIAGNOSTICS
    return xl_webview_construct(debug, host, report, user);
#else
    void *window = webview_create(debug, host);
    if (!window && report) {
        xl_webview_detail detail = {WEBVIEW_ERROR_UNSPECIFIED, "Unable to initialize the platform WebView"};
        report(&detail, user);
    }
    return window;
#endif
}

XL_EXPORT int xl_webview_detail_code(void *data) { return ((const xl_webview_detail *)data)->code; }
XL_EXPORT const char *xl_webview_detail_message(void *data) { return ((const xl_webview_detail *)data)->message; }

static bool in_callback(webview_t w)
{
    for (struct invocation *scope = invocations; scope; scope = scope->previous)
        if (scope->window == w) return true;
    return false;
}

// WebView2 runs an inner message pump while adding a document script.
// Hold any posted application actions until the outermost script call
// returns. A close in that nested pump can prevent script completion.
static _Thread_local unsigned script_depth;
static _Thread_local struct slot *pending_head, *pending_tail;
static void finish_script(void);

// Direct requests and native callbacks can still run during a script call.
// Keep a per-thread stack so another view may update its own scripts safely.
static _Thread_local struct invocation *installations;

static bool installing(webview_t w)
{
    for (struct invocation *scope = installations; scope; scope = scope->previous)
        if (scope->window == w) return true;
    return false;
}

static bool enter_script(struct invocation *scope, webview_t w)
{
    if (installing(w)) return false;
    scope->previous = installations;
    scope->window = w;
    installations = scope;
    ++script_depth;
    return true;
}

static void leave_script(void)
{
    installations = installations->previous;
    finish_script();
}

static struct slot *cancel_pending(webview_t window)
{
    struct slot *retired = NULL;
    pending_tail = NULL;
    for (struct slot **link = &pending_head; *link;) {
        struct slot *slot = *link;
        if (slot->window == window) {
            *link = slot->next;
            slot->next = retired;
            retired = slot;
        } else {
            pending_tail = slot;
            link = &slot->next;
        }
    }
    return retired;
}

// A failed close leaves the session usable. Keep the original binding
// tokens and all outstanding dispatches except those already drained by
// the backend. A nested pump can destroy another window on this thread.
struct closing_window {
    struct closing_window *previous;
    struct slot *detached;
};
static _Thread_local struct closing_window *closing;

static void restore_slots(struct slot **detached)
{
    lock_slots();
    for (struct slot **link = detached; *link;) {
        struct slot *slot = *link;
        if (slot->token) {
            *link = slot->next;
            slot->next = slots;
            slots = slot;
        } else {
            link = &slot->next;
        }
    }
    unlock_slots();
}

XL_EXPORT int xl_webview_destroy(void *w)
{
    if ((w && active_loop == w) || in_callback(w) || installing(w)) return WEBVIEW_ERROR_INVALID_STATE;

    // A native dispatch already queued by the engine only holds a serial
    // token. Detach slots before destroy can drain that queue.
    struct closing_window scope = {closing, retire_slots(w, NULL)};
    closing = &scope;
    int status = webview_destroy(w);
    closing = scope.previous;
    if (status != WEBVIEW_ERROR_OK) restore_slots(&scope.detached);
    else release_slots(cancel_pending(w));
    release_slots(scope.detached);
    return status;
}
XL_EXPORT int xl_webview_collect(void);

XL_EXPORT int xl_webview_run(void *w)
{
    if (active_loop || invocations || installations) return WEBVIEW_ERROR_INVALID_STATE;
    active_loop = w;
    int status = webview_run(w);
    active_loop = NULL;
    xl_webview_collect();
    return status;
}
XL_EXPORT void *xl_webview_window(void *w) { return webview_get_window(w); }
XL_EXPORT void *xl_webview_native_handle(void *w, int kind)
{
    return webview_get_native_handle(w, (webview_native_handle_kind_t)kind);
}
XL_EXPORT int xl_webview_title(void *w, const char *title) { return webview_set_title(w, title); }
XL_EXPORT int xl_webview_size(void *w, int width, int height, int hint)
{
    return webview_set_size(w, width, height, (webview_hint_t)hint);
}
XL_EXPORT int xl_webview_html(void *w, const char *html) { return webview_set_html(w, html); }
XL_EXPORT int xl_webview_url(void *w, const char *url) { return webview_navigate(w, url); }
XL_EXPORT int xl_webview_init(void *w, const char *js)
{
    struct invocation scope;
    if (!enter_script(&scope, w)) return WEBVIEW_ERROR_INVALID_STATE;
    int status = webview_init(w, js);
    leave_script();
    return status;
}
XL_EXPORT int xl_webview_eval(void *w, const char *js) { return webview_eval(w, js); }
// Raw C compatibility entry point. Managed replies use a cancellable slot.
XL_EXPORT int xl_webview_return(void *w, const char *id, int status, const char *json)
{
    return webview_return(w, id, status, json);
}

XL_EXPORT const webview_version_info_t *xl_webview_version(void) { return webview_version(); }
XL_EXPORT unsigned xl_webview_major(const webview_version_info_t *info) { return info->version.major; }
XL_EXPORT unsigned xl_webview_minor(const webview_version_info_t *info) { return info->version.minor; }
XL_EXPORT unsigned xl_webview_patch(const webview_version_info_t *info) { return info->version.patch; }
XL_EXPORT const char *xl_webview_version_number(const webview_version_info_t *info) { return info->version_number; }
XL_EXPORT const char *xl_webview_pre_release(const webview_version_info_t *info) { return info->pre_release; }
XL_EXPORT const char *xl_webview_build_metadata(const webview_version_info_t *info) { return info->build_metadata; }

struct request {
    const char *id;
    const char *json;
};

XL_EXPORT const char *xl_webview_id(const struct request *request) { return request->id; }
XL_EXPORT const char *xl_webview_json(const struct request *request) { return request->json; }

static void on_request(const char *id, const char *json, void *serial)
{
    // Pin the registration before dropping the registry lock. Hold may
    // re-enter unbind, and the original user must outlive that call.
    lock_slots();
    struct slot *slot = slots;
    while (slot && slot->token != (uintptr_t)serial) slot = slot->next;
    if (slot) atomic_fetch_add_explicit(&slot->references, 1, memory_order_relaxed);
    unlock_slots();
    if (!slot) return;

    webview_t window = slot->window;
    if (!webview_get_window(window)) {
        release_slot(slot);
        return;
    }
    struct invocation scope = {invocations, window};
    invocations = &scope;
    xl_webview_callback_owner owner = slot->owner;
    void *user = slot->user;
    xl_webview_handler handler = owner.Hold(user) ? slot->handler : NULL;
    release_slot(slot);
    struct request request = {id, json};
    if (!handler || handler(&request, user) != 0) {
        if (webview_get_window(window)) xl_webview_post_reply(window, id, 1, "null");
        terminate_loop(window);
    }
    if (handler) owner.Drop(user);
    invocations = scope.previous;
}

static int bind_handler(void *w, const char *name, xl_webview_handler handler, void *user,
                        const xl_webview_callback_owner *owner, uintptr_t *registered)
{
    if (!name || !handler) return WEBVIEW_ERROR_INVALID_ARGUMENT;
    struct invocation scope;
    if (!enter_script(&scope, w)) return WEBVIEW_ERROR_INVALID_STATE;
    struct slot *slot = make_slot(w, name, user, owner);
    int status = WEBVIEW_ERROR_UNSPECIFIED;
    if (slot) {
        slot->handler = handler;
        uintptr_t serial = publish(slot);
        if (serial) {
            status = webview_bind(w, name, on_request, (void *)serial);
            if (status != WEBVIEW_ERROR_OK) release_slot(take_slot(serial));
            else if (registered) *registered = serial;
        } else {
            release_slot(slot);
        }
    }
    leave_script();
    return status;
}

XL_EXPORT int xl_webview_bind(void *w, const char *name, xl_webview_handler handler, void *user,
                             const xl_webview_callback_owner *owner)
{
    return bind_handler(w, name, handler, user, owner, NULL);
}

static int remove_script(void *w, const char *name)
{
    struct invocation scope;
    if (!enter_script(&scope, w)) return WEBVIEW_ERROR_INVALID_STATE;
    int status = webview_unbind(w, name);
    // Reposted actions must not see or retire the previous registration.
    struct slot *retired = status == WEBVIEW_ERROR_OK ? retire_slots(w, name) : NULL;
    leave_script();
    release_slots(retired);
    return status;
}

XL_EXPORT int xl_webview_unbind(void *w, const char *name)
{
    return remove_script(w, name);
}

static int stop_on_gui_thread(void *window);

static void on_dispatch(webview_t window, void *serial)
{
    struct slot *slot = take_slot((uintptr_t)serial);
    if (!slot) {
        // The native queue consumed this message while closing. Never
        // restore it or release its owner inside the backend destructor.
        for (struct closing_window *scope = closing; scope; scope = scope->previous)
            for (struct slot *s = scope->detached; s; s = s->next)
                if (s->token == (uintptr_t)serial) {
                    s->token = 0;
                    return;
                }
        return;
    }
    if (script_depth) {
        slot->next = NULL;
        if (pending_tail) pending_tail->next = slot;
        else pending_head = slot;
        pending_tail = slot;
        return;
    }
    struct invocation scope = {invocations, window};
    invocations = &scope;
    // Stop targets the shared event pump. Other queued actions belong to
    // a live view and must not run after its native top-level was closed.
    if ((slot->action == stop_on_gui_thread || webview_get_window(window)) &&
        slot->action(slot->user) != 0) terminate_loop(window);
    release_slot(slot);
    invocations = scope.previous;
}

static int post_action(struct slot *slot)
{
    webview_t w = slot->window;
    uintptr_t serial = publish(slot);
    if (!serial) {
        release_slot(slot);
        return WEBVIEW_ERROR_UNSPECIFIED;
    }
    int status = webview_dispatch(w, on_dispatch, (void *)serial);
    if (status != WEBVIEW_ERROR_OK) release_slot(take_slot(serial));
    return status;
}

static void finish_script(void)
{
    if (--script_depth) return;
    while (pending_head) {
        struct slot *slot = pending_head;
        pending_head = slot->next;
        if (!pending_head) pending_tail = NULL;
        // Republish with a new identifier. Late deliveries of the original
        // message cannot consume the requeued action.
        if (post_action(slot) != WEBVIEW_ERROR_OK && active_loop)
            terminate_loop(active_loop);
    }
}

XL_EXPORT int xl_webview_dispatch(void *w, xl_webview_action action, void *user,
                                 const xl_webview_callback_owner *owner)
{
    if (!action) return WEBVIEW_ERROR_INVALID_ARGUMENT;
    struct slot *slot = make_slot(w, NULL, user, owner);
    if (!slot) return WEBVIEW_ERROR_UNSPECIFIED;
    slot->action = action;
    return post_action(slot);
}

static bool borrowed_reference(const void *context) { return context != NULL; }
static const xl_webview_callback_owner borrowed_owner = {
    .Hold = borrowed_reference, .Drop = borrowed_reference
};

// In 0.12.0 resolve() queues a lambda capturing the engine. The Windows
// destructor releases the controller before draining that queue, and GTK
// hosts can keep pumping after destruction. Keep the same onReply protocol
// but queue only a slot token. Closing the window retires the script too.
static size_t quoted_text(char *out, const char *text)
{
    static const char digits[] = "0123456789abcdef";
    size_t n = 1;
    if (out) out[0] = '"';
    for (const unsigned char *s = (const unsigned char *)text; *s; ++s) {
        if (n > SIZE_MAX - 7) return SIZE_MAX;
        if (*s < 32 || *s == 127) {
            if (out) {
                memcpy(out + n, "\\u00", 4);
                out[n + 4] = digits[*s >> 4];
                out[n + 5] = digits[*s & 15];
            }
            n += 6;
        } else {
            if (*s == '"' || *s == '\\') {
                if (out) out[n] = '\\';
                ++n;
            }
            if (out) out[n] = (char)*s;
            ++n;
        }
    }
    if (out) out[n] = '"';
    return n + 1;
}

static int eval_reply(void *user)
{
    struct slot *reply = user;
    // As in resolve(), the caller has already received the queue status.
    webview_eval(reply->window, reply->payload);
    return 0;
}

XL_EXPORT int xl_webview_post_reply(void *w, const char *id, int status, const char *json)
{
    if (!w || !id || !json) return WEBVIEW_ERROR_INVALID_ARGUMENT;
    static const char prefix[] = "window.__webview__.onReply(";
    static const char empty[] = "undefined";
    char middle[32];
    int used = snprintf(middle, sizeof(middle), ", %d, ", status);
    if (used < 0 || (size_t)used >= sizeof(middle)) return WEBVIEW_ERROR_UNSPECIFIED;

    size_t size = sizeof(prefix) - 1 + (size_t)used + sizeof(");");
    size_t key = quoted_text(NULL, id);
    size_t value = *json ? quoted_text(NULL, json) : sizeof(empty) - 1;
    if (key > SIZE_MAX - size || value > SIZE_MAX - size - key) return WEBVIEW_ERROR_UNSPECIFIED;
    struct slot *slot = allocate_slot(w, size + key + value);
    if (!slot) return WEBVIEW_ERROR_UNSPECIFIED;
    slot->user = slot;
    slot->owner = borrowed_owner;
    slot->action = eval_reply;

    char *out = slot->payload;
    memcpy(out, prefix, sizeof(prefix) - 1);
    out += sizeof(prefix) - 1;
    out += quoted_text(out, id);
    memcpy(out, middle, (size_t)used);
    out += used;
    if (*json) quoted_text(out, json);
    else memcpy(out, empty, value);
    memcpy(out + value, ");", sizeof(");"));
    return post_action(slot);
}

static int stop_on_gui_thread(void *window)
{
    return terminate_loop(window);
}

XL_EXPORT int xl_webview_stop(void *w)
{
    // PostQuitMessage targets the calling thread. GTK also needs to resolve
    // the pump owner on the GUI thread before requesting termination.
    if (!w) return WEBVIEW_ERROR_INVALID_ARGUMENT;
    if (!active_loop && !in_callback(w))
        return xl_webview_dispatch(w, stop_on_gui_thread, w, &borrowed_owner);
    return terminate_loop(w);
}

struct synchronous_binding {
    xl_webview_handler handler;
    void *user;
};

static int call_synchronous(void *request, void *context)
{
    struct synchronous_binding *binding = context;
    return binding->handler(request, binding->user);
}

XL_EXPORT int xl_webview_run_binding(void *w, const char *name, xl_webview_handler handler, void *user)
{
    if (!handler) return WEBVIEW_ERROR_INVALID_ARGUMENT;
    if (active_loop || invocations || installations) return WEBVIEW_ERROR_INVALID_STATE;
    struct synchronous_binding binding = {handler, user};
    uintptr_t serial = 0;
    int status = bind_handler(w, name, call_synchronous, &binding, &borrowed_owner, &serial);
    if (status != WEBVIEW_ERROR_OK) return status;
    // WebView2 can pump queued dispatches while installing a user script.
    // If one closed this window, its quit message may already be consumed.
    int run_status = webview_get_window(w) ? xl_webview_run(w) : WEBVIEW_ERROR_OK;
    // Detach even on native failure. No queued callback may use this stack
    // frame after return, and a replacement with the same name must survive.
    struct slot *original = take_slot(serial);
    if (!original) return run_status;
    status = webview_get_window(w) ? remove_script(w, name) : WEBVIEW_ERROR_OK;
    release_slot(original);
    return run_status != WEBVIEW_ERROR_OK ? run_status : status;
}

// The worker-safe subset can overlap an owner-thread close. Keep the
// session stable after close, and count entries only while calling into
// the SDK. Never hold the slots lock across a GUI call or closure release.
struct webview_session {
    webview_t window;
    size_t users;
    bool native_closed;
    uintptr_t owner;
    struct webview_session *next;
};

// OS thread IDs can be reused after the original GUI thread exits.
static _Thread_local uintptr_t gui_owner;
static _Thread_local bool collecting;
static uintptr_t next_owner = 1;
static struct webview_session *deferred;

static bool session_owner(const struct webview_session *s)
{
    return gui_owner && gui_owner == s->owner;
}

static struct webview_session *session_allocate(void)
{
    if (!gui_owner) {
        lock_slots();
        if (next_owner) gui_owner = next_owner++;
        unlock_slots();
        if (!gui_owner) return NULL;
    }
    struct webview_session *s = calloc(1, sizeof(*s));
    if (s) s->owner = gui_owner;
    return s;
}

XL_EXPORT void *xl_webview_session_create(int debug, void *host)
{
    struct webview_session *s = session_allocate();
    if (!s) return NULL;
    s->window = xl_webview_create_with_host(debug, host);
    if (s->window) return s;
    free(s);
    return NULL;
}

XL_EXPORT void *xl_webview_session_create_detailed(int debug, void *host, xl_webview_handler report, void *user)
{
    struct webview_session *s = session_allocate();
    if (!s) {
        xl_webview_detail error = {WEBVIEW_ERROR_UNSPECIFIED, "Unable to allocate WebView session"};
        if (report) report(&error, user);
        return NULL;
    }
    s->window = xl_webview_create_detailed(debug, host, report, user);
    if (s->window) return s;
    free(s);
    return NULL;
}

// Only the creator can obtain a plain handle and call the GUI-only API.
XL_EXPORT void *xl_webview_session_window(void *opaque)
{
    struct webview_session *s = opaque;
    if (!s || !session_owner(s) || !s->window || s->native_closed) return NULL;
    if (webview_get_window(s->window)) return s->window;
    // Both backends clear the UI window before destroying the C++ object.
    // Publish that observation to workers, but keep the object for close().
    lock_slots();
    s->native_closed = true;
    unlock_slots();
    return NULL;
}

static webview_t session_enter(struct webview_session *s, bool stopping)
{
    if (!s) return NULL;
    if (!stopping && session_owner(s) && !xl_webview_session_window(s)) return NULL;
    lock_slots();
    webview_t window = stopping || !s->native_closed ? s->window : NULL;
    if (window) ++s->users;
    unlock_slots();
    return window;
}

static int session_leave(struct webview_session *s, int status)
{
    lock_slots();
    --s->users;
    unlock_slots();
    return status;
}

XL_EXPORT int xl_webview_session_dispatch(void *opaque, xl_webview_action action, void *user,
                                           const xl_webview_callback_owner *owner)
{
    webview_t w = session_enter(opaque, false);
    if (!w) return WEBVIEW_ERROR_INVALID_STATE;
    return session_leave(opaque, xl_webview_dispatch(w, action, user, owner));
}

XL_EXPORT int xl_webview_session_stop(void *opaque)
{
    webview_t w = session_enter(opaque, true);
    if (!w) return WEBVIEW_ERROR_INVALID_STATE;
    // A caller running its own GUI loop is still a worker for a window
    // created elsewhere. Only the destination thread can choose its pump.
    int status = session_owner(opaque) ? xl_webview_stop(w) :
                 xl_webview_dispatch(w, stop_on_gui_thread, w, &borrowed_owner);
    return session_leave(opaque, status);
}

XL_EXPORT int xl_webview_session_return(void *opaque, const char *id, int status, const char *json)
{
    webview_t w = session_enter(opaque, false);
    if (!w) return WEBVIEW_ERROR_INVALID_STATE;
    return session_leave(opaque, xl_webview_post_reply(w, id, status, json));
}

XL_EXPORT int xl_webview_session_close(void *opaque, int repeated_ok)
{
    struct webview_session *s = opaque;
    if (!s || !session_owner(s)) return WEBVIEW_ERROR_INVALID_STATE;
    lock_slots();
    webview_t w = s->window;
    if (!w || s->users || active_loop == w || in_callback(w) || installing(w)) {
        unlock_slots();
        return !w && repeated_ok ? WEBVIEW_ERROR_OK : WEBVIEW_ERROR_INVALID_STATE;
    }
    // Retire before entering the backend, which can drain a queued post
    // or run application cleanup. A stale session cannot target a new window.
    s->window = NULL;
    unlock_slots();
    int status = xl_webview_destroy(w);
    if (status != WEBVIEW_ERROR_OK) {
        lock_slots();
        s->window = w;
        unlock_slots();
    }
    return status;
}

static void defer_session(struct webview_session *s)
{
    lock_slots();
    s->next = deferred;
    deferred = s;
    unlock_slots();
}

// Take one snapshot. Backend destruction may run queued callbacks or drop
// more windows. Failed destroys remain owned and can be retried later.
XL_EXPORT int xl_webview_collect(void)
{
    if (!gui_owner || collecting || invocations || installations) return 0;
    collecting = true;
    struct webview_session *ready = NULL;
    lock_slots();
    for (struct webview_session **link = &deferred; *link;) {
        struct webview_session *s = *link;
        if (!session_owner(s) || s->users || s->window == active_loop) {
            link = &s->next;
            continue;
        }
        *link = s->next;
        s->next = ready;
        ready = s;
    }
    unlock_slots();

    int count = 0;
    while (ready) {
        struct webview_session *s = ready;
        ready = s->next;
        if (xl_webview_session_close(s, 1) == WEBVIEW_ERROR_OK) {
            free(s);
            ++count;
        } else {
            defer_session(s);
        }
    }
    collecting = false;
    return count;
}

// A queued wake-up never borrows the session. It can arrive after the
// owner thread has already reclaimed the window and reused its address.
static void session_wakeup(webview_t window, void *opaque)
{
    (void)window;
    (void)opaque;
    xl_webview_collect();
}

XL_EXPORT void xl_webview_session_drop(void *opaque)
{
    struct webview_session *s = opaque;
    if (!s) return;
    if (!s->window || (session_owner(s) && !collecting && !invocations &&
                       xl_webview_session_close(s, 1) == WEBVIEW_ERROR_OK)) {
        free(s);
        return;
    }

    // Hold a submission reference until dispatch returns. If the pump
    // has stopped, the owner can explicitly collect after joining workers.
    lock_slots();
    bool notify = !s->native_closed;
    if (notify) ++s->users;
    unlock_slots();
    defer_session(s);
    if (notify) {
        webview_dispatch(s->window, session_wakeup, NULL);
        session_leave(s, WEBVIEW_ERROR_OK);
    }
}
