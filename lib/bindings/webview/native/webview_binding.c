#include <webview/webview.h>
#include "../include/webview_binding_abi.h"

#ifdef XL_SERVICE_BUILD_DLL
#define XL_EXPORT __declspec(dllexport)
#else
#define XL_EXPORT __attribute__((visibility("default")))
#endif

XL_EXPORT void *xl_webview_create(int debug) { return webview_create(debug, 0); }
XL_EXPORT int xl_webview_destroy(void *w) { return webview_destroy(w); }
XL_EXPORT int xl_webview_run(void *w) { return webview_run(w); }
XL_EXPORT int xl_webview_stop(void *w) { return webview_terminate(w); }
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

struct request {
    const char *id;
    const char *json;
};

struct binding {
    void *window;
    xl_webview_handler handler;
    void *user;
};

XL_EXPORT const char *xl_webview_id(const struct request *request) { return request->id; }
XL_EXPORT const char *xl_webview_json(const struct request *request) { return request->json; }

static void on_request(const char *id, const char *json, void *user)
{
    struct binding *binding = user;
    struct request request = {id, json};
    if (binding->handler(&request, binding->user) != 0) {
        webview_return(binding->window, id, 1, "null");
        webview_terminate(binding->window);
    }
}

XL_EXPORT int xl_webview_run_binding(void *w, const char *name, xl_webview_handler handler, void *user)
{
    if (!handler) return WEBVIEW_ERROR_INVALID_ARGUMENT;
    struct binding binding = {w, handler, user};
    int status = webview_bind(w, name, on_request, &binding);
    if (status != WEBVIEW_ERROR_OK) return status;
    int run_status = webview_run(w);
    status = webview_unbind(w, name);
    return run_status != WEBVIEW_ERROR_OK ? run_status : status;
}
