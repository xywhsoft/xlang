#pragma once

// The receiver borrows a detail only while its synchronous call is active.
typedef struct {
    int code;
    const char *message;
} xl_webview_detail;
typedef int (*xl_webview_report)(void *, void *);

#ifdef __cplusplus
extern "C" {
#endif
void *xl_webview_construct(int debug, void *host, xl_webview_report report, void *user);
#ifdef __cplusplus
}
#endif
