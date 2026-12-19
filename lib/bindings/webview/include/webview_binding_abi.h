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

void *xl_webview_create_detailed(int debug, void *host, xl_webview_handler report, void *user);
int xl_webview_post_reply(void *window, const char *id, int status, const char *json);
int xl_webview_run_binding(void *window, const char *name, xl_webview_handler handler, void *user);
int xl_webview_bind(void *window, const char *name, xl_webview_handler handler, void *user,
                   const xl_webview_callback_owner *owner);
int xl_webview_dispatch(void *window, xl_webview_action action, void *user,
                       const xl_webview_callback_owner *owner);

// An xlang Window retains this stable allocation until the last reference
// goes away. Explicit close retires only the GUI backend.
void *xl_webview_session_create(int debug, void *host);
void *xl_webview_session_create_detailed(int debug, void *host, xl_webview_handler report, void *user);
void *xl_webview_session_window(void *session);
int xl_webview_session_close(void *session, int repeated_ok);
void xl_webview_session_drop(void *session);
int xl_webview_session_dispatch(void *session, xl_webview_action action, void *user,
                                const xl_webview_callback_owner *owner);
int xl_webview_session_stop(void *session);
int xl_webview_session_return(void *session, const char *id, int status, const char *json);
