#include "webview_binding_abi.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>

#ifdef _WIN32
#include <windows.h>
#include <objbase.h>
#else
#include <gtk/gtk.h>
#endif

void *xl_webview_create_with_host(int debug, void *host);
int xl_webview_destroy(void *window);
int xl_webview_unbind(void *window, const char *name);
void *xl_webview_window(void *window);
void *xl_webview_native_handle(void *window, int kind);

int xl_webview_run(void *window);
int xl_webview_stop(void *window);
int xl_webview_html(void *window, const char *html);
struct request;
const char *xl_webview_id(const struct request *request);
const char *xl_webview_json(const struct request *request);
int xl_webview_return(void *window, const char *id, int status, const char *json);

struct action_state {
    unsigned holds;
    unsigned drops;
    unsigned calls;
};

static bool hold(const void *context)
{
    ++((struct action_state *)context)->holds;
    return true;
}

static bool drop(const void *context)
{
    ++((struct action_state *)context)->drops;
    return true;
}

static bool refuse_hold(const void *context)
{
    ++((struct action_state *)context)->holds;
    return false;
}

static int action(void *context)
{
    ++((struct action_state *)context)->calls;
    return 0;
}

static int binding(void *request, void *context)
{
    (void)request;
    return action(context);
}

// Use the SDK and the cancellable reply path alternately in one document.
// Await every reply before shutdown. The original C function posts work
// that references its engine until the browser consumes the reply.
struct reply_test {
    struct action_state owner;
    void *view;
    unsigned completed;
};

static int compare_reply(void *request, void *context)
{
    static const struct { int status; const char *body; } cases[] = {
        {0, ""}, {0, "null"}, {0, "{\"bin\":\"A\\n17\",\"n\":4}"},
        {1, ""}, {-37, "\"hold\""}, {0, "{"}
    };
    struct reply_test *test = context;
    const char *id = xl_webview_id(request);
    const char *args = xl_webview_json(request);
    unsigned step = test->owner.calls++;
    unsigned index = step / 2;
    assert(id && *id);
    if (index == sizeof(cases) / sizeof(*cases)) {
        assert(!strcmp(args, "[true]"));
        ++test->completed;
        assert(!xl_webview_stop(test->view));
        return 0;
    }
    assert(!strcmp(args, "[]"));
    int result = (step % 2 ? xl_webview_post_reply : xl_webview_return)(
        test->view, id, cases[index].status, cases[index].body);
    assert(!result);
    return 0;
}

static void test_reply_equivalence(void *view, const xl_webview_callback_owner *owner)
{
    struct reply_test test = {.view = view};
    assert(!xl_webview_bind(view, "probeReply", compare_reply, &test, owner));
    assert(!xl_webview_html(view,
        "<script>async function sample(){try{return [true,await probeReply()]}"
        "catch(e){return [false,e]}}"
        "window.onload=async function(){const checks=[x=>x===undefined,x=>x===null,"
        "x=>x.bin==='A\\n17'&&x.n===4,x=>x===undefined,x=>x==='hold',x=>x instanceof Error];"
        "let ok=true;for(let i=0;i<checks.length;i++){"
        "const [a,x]=await sample(),[b,y]=await sample();"
        "ok=ok&&a===(i<3)&&b===a&&checks[i](x)&&checks[i](y)}probeReply(ok)};</script>"));
    assert(!xl_webview_run(view));
    assert(test.completed == 1 && test.owner.calls == 13);
    assert(!xl_webview_unbind(view, "probeReply"));
    assert(test.owner.holds == 14 && test.owner.drops == test.owner.holds);
    puts("WebView 6 reply pairs and balanced owners ok");
}

#ifndef _WIN32
static void count_destruction(GtkWidget *widget, unsigned *count)
{
    (void)widget;
    ++*count;
}
#endif

int main(void)
{
#ifdef _WIN32
    HRESULT apartment = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    assert(SUCCEEDED(apartment));
    HWND host = CreateWindowExW(0, L"STATIC", L"WebView host fixture",
                               WS_OVERLAPPEDWINDOW, 0, 0, 320, 240,
                               NULL, NULL, GetModuleHandleW(NULL), NULL);
    assert(host);
#else
    assert(gtk_init_check(NULL, NULL));
    GtkWidget *host = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    unsigned destructions = 0;
    g_signal_connect(host, "destroy", G_CALLBACK(count_destruction), &destructions);
#endif
    void *view = xl_webview_create_with_host(0, host);
    assert(view && xl_webview_window(view) == (void *)host);
    assert(xl_webview_native_handle(view, 0) == (void *)host);
    assert(xl_webview_native_handle(view, 1));
    assert(xl_webview_native_handle(view, 2));
    assert(!xl_webview_native_handle(view, -1));

    xl_webview_callback_owner owner = {.Hold = hold, .Drop = drop};
    xl_webview_callback_owner refusing_owner = {.Hold = refuse_hold, .Drop = drop};
    struct action_state refused = {0};
    assert(xl_webview_bind(view, "", binding, &refused, &refusing_owner) == -1);
    assert(refused.holds == 1 && refused.drops == 0 && refused.calls == 0);
    assert(xl_webview_unbind(view, "") == 2);

    struct action_state registered = {0};
    struct action_state duplicate = {0};
    assert(xl_webview_bind(view, "", binding, &registered, &owner) == 0);
    assert(xl_webview_bind(view, "", binding, &duplicate, &owner) == 1);
    assert(duplicate.holds == 1 && duplicate.drops == 1 && duplicate.calls == 0);
    assert(registered.holds == 1 && registered.drops == 0 && registered.calls == 0);
    assert(xl_webview_unbind(view, "") == 0);
    assert(registered.drops == 1 && registered.calls == 0);
    assert(xl_webview_unbind(view, "") == 2);

    test_reply_equivalence(view, &owner);
    struct action_state state = {0};
    assert(xl_webview_dispatch(view, action, &state, &owner) == 0);
    assert(state.holds == 1);
    assert(xl_webview_destroy(view) == 0);
    assert(state.drops == 1 && state.calls == 0);
    assert(registered.drops == 1 && duplicate.drops == 1 && refused.drops == 0);

#ifdef _WIN32
    assert(IsWindow(host));
    DestroyWindow(host);
    CoUninitialize();
#else
    assert(destructions == 0);
    gtk_widget_destroy(host);
    assert(destructions == 1);
#endif
    return 0;
}
