#pragma once

#include <stdbool.h>
#include <xrt_decl.h>

typedef struct {
    xrtownershipref reference;
    bool (*Hold)(const void *);
    bool (*Drop)(const void *);
} xl_webview_callback_owner;

typedef int (*xl_webview_handler)(void *, void *);
typedef int (*xl_webview_action)(void *);

int xl_webview_run_binding(void *window, const char *name, xl_webview_handler handler, void *user);
int xl_webview_bind(void *window, const char *name, xl_webview_handler handler, void *user,
                   const xl_webview_callback_owner *owner);
int xl_webview_dispatch(void *window, xl_webview_action action, void *user,
                       const xl_webview_callback_owner *owner);
