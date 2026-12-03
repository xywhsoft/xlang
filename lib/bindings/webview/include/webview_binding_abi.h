#pragma once

typedef int (*xl_webview_handler)(void *, void *);
int xl_webview_run_binding(void *window, const char *name, xl_webview_handler handler, void *user);
