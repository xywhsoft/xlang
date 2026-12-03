#include <webview/webview.h>
#include "../include/webview_binding_abi.h"
#include <stdint.h>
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
    uintptr_t token;
    webview_t window;
    xl_webview_handler handler;
    xl_webview_action action;
    void *user;
    xl_webview_callback_owner owner;
    char name[];
};

struct invocation {
    struct invocation *previous;
    webview_t window;
};

static struct slot *slots;
static uintptr_t next_token = 1;
static _Thread_local struct invocation *invocations;

static struct slot *make_slot(webview_t window, const char *name, void *user,
                              const xl_webview_callback_owner *owner)
{
    if (!owner || !owner->Hold || !owner->Drop || !user) return NULL;
    size_t size = name ? strlen(name) + 1 : 1;
    if (size > SIZE_MAX - sizeof(struct slot)) return NULL;
    struct slot *slot = calloc(1, sizeof(*slot) + size);
    if (!slot) return NULL;
    if (!owner->Hold(user)) {
        free(slot);
        return NULL;
    }
    slot->window = window;
    slot->user = user;
    slot->owner = *owner;
    if (name) memcpy(slot->name, name, size);
    return slot;
}

static void release_slot(struct slot *slot)
{
    if (slot) {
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
        if (slot->window == window && (!name || (slot->handler && strcmp(name, slot->name) == 0))) {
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
XL_EXPORT int xl_webview_destroy(void *w)
{
    for (struct invocation *scope = invocations; scope; scope = scope->previous)
        if (scope->window == w) return WEBVIEW_ERROR_INVALID_STATE;

    // A native dispatch already queued by the engine only holds a serial
    // token. Detach slots before destroy can drain that queue.
    struct slot *retired = retire_slots(w, NULL);
    int status = webview_destroy(w);
    release_slots(retired);
    return status;
}
XL_EXPORT int xl_webview_run(void *w) { return webview_run(w); }
XL_EXPORT int xl_webview_stop(void *w) { return webview_terminate(w); }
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
XL_EXPORT int xl_webview_init(void *w, const char *js) { return webview_init(w, js); }
XL_EXPORT int xl_webview_eval(void *w, const char *js) { return webview_eval(w, js); }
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
    webview_t window = NULL;
    xl_webview_handler handler = NULL;
    void *user = NULL;
    xl_webview_callback_owner owner = {0};
    lock_slots();
    for (struct slot *slot = slots; slot; slot = slot->next) {
        if (slot->token != (uintptr_t)serial) continue;
        if (slot->owner.Hold(slot->user)) {
            window = slot->window;
            handler = slot->handler;
            user = slot->user;
            owner = slot->owner;
        }
        break;
    }
    unlock_slots();
    if (!handler) return;
    struct request request = {id, json};
    struct invocation scope = {invocations, window};
    invocations = &scope;
    if (handler(&request, user) != 0) {
        webview_return(window, id, 1, "null");
        webview_terminate(window);
    }
    owner.Drop(user);
    invocations = scope.previous;
}

XL_EXPORT int xl_webview_bind(void *w, const char *name, xl_webview_handler handler, void *user,
                             const xl_webview_callback_owner *owner)
{
    if (!name || !*name || !handler) return WEBVIEW_ERROR_INVALID_ARGUMENT;
    struct slot *slot = make_slot(w, name, user, owner);
    if (!slot) return WEBVIEW_ERROR_UNSPECIFIED;
    slot->handler = handler;
    uintptr_t serial = publish(slot);
    if (!serial) {
        release_slot(slot);
        return WEBVIEW_ERROR_UNSPECIFIED;
    }
    int status = webview_bind(w, name, on_request, (void *)serial);
    if (status != WEBVIEW_ERROR_OK) release_slot(take_slot(serial));
    return status;
}

XL_EXPORT int xl_webview_unbind(void *w, const char *name)
{
    int status = webview_unbind(w, name);
    if (status == WEBVIEW_ERROR_OK) release_slots(retire_slots(w, name));
    return status;
}

static void on_dispatch(webview_t window, void *serial)
{
    struct slot *slot = take_slot((uintptr_t)serial);
    if (!slot) return;
    struct invocation scope = {invocations, window};
    invocations = &scope;
    if (slot->action(slot->user) != 0) webview_terminate(window);
    release_slot(slot);
    invocations = scope.previous;
}

XL_EXPORT int xl_webview_dispatch(void *w, xl_webview_action action, void *user,
                                 const xl_webview_callback_owner *owner)
{
    if (!action) return WEBVIEW_ERROR_INVALID_ARGUMENT;
    struct slot *slot = make_slot(w, NULL, user, owner);
    if (!slot) return WEBVIEW_ERROR_UNSPECIFIED;
    slot->action = action;
    uintptr_t serial = publish(slot);
    if (!serial) {
        release_slot(slot);
        return WEBVIEW_ERROR_UNSPECIFIED;
    }
    int status = webview_dispatch(w, on_dispatch, (void *)serial);
    if (status != WEBVIEW_ERROR_OK) release_slot(take_slot(serial));
    return status;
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

static bool synchronous_reference(const void *context) { return context != NULL; }

// Preserve the entry point used by standalone programs built with webview 2.0.
XL_EXPORT int xl_webview_run_binding(void *w, const char *name, xl_webview_handler handler, void *user)
{
    if (!handler) return WEBVIEW_ERROR_INVALID_ARGUMENT;
    struct synchronous_binding binding = {handler, user};
    xl_webview_callback_owner owner = {.Hold = synchronous_reference, .Drop = synchronous_reference};
    int status = xl_webview_bind(w, name, call_synchronous, &binding, &owner);
    if (status != WEBVIEW_ERROR_OK) return status;
    int run_status = webview_run(w);
    status = xl_webview_unbind(w, name);
    return run_status != WEBVIEW_ERROR_OK ? run_status : status;
}
