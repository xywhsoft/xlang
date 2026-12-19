// Build the SDK's C entry points and the diagnostic constructor in one
// translation unit. All windows are destroyed by the same webview_destroy.
#define WEBVIEW_BUILD_SHARED
#include <webview/webview.h>
#include "webview_diagnostics.h"

static void report_exception(std::exception_ptr current, xl_webview_report report, void *user)
{
    // The exception and its message stay alive through the call. No C++
    // exception, string or allocator-owned buffer crosses the ABI.
    while (current && report) {
        try {
            std::rethrow_exception(current);
        } catch (const webview::exception &e) {
            xl_webview_detail detail{e.error().code(), e.what()};
            if (report(&detail, user) != 0) return;
            current = e.cause();
        } catch (const std::exception &e) {
            xl_webview_detail detail{WEBVIEW_ERROR_UNSPECIFIED, e.what()};
            report(&detail, user);
            return;
        } catch (...) {
            xl_webview_detail detail{WEBVIEW_ERROR_UNSPECIFIED, "Unknown WebView exception"};
            report(&detail, user);
            return;
        }
    }
}

extern "C" WEBVIEW_API void *xl_webview_construct(int debug, void *host, xl_webview_report report, void *user)
{
    try {
        return new webview::webview{debug != 0, host};
    } catch (...) {
        report_exception(std::current_exception(), report, user);
        return nullptr;
    }
}
