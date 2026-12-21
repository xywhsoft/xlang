/* Built as a test-only host. No symbols from this fixture enter the package bridge. */
#ifdef _WIN32
#include <windows.h>
#include <objbase.h>
#define API __declspec(dllexport)

API int fixture_enter_unavailable(void)
{
    // A top-level Win32 WebView requires STA. Use MTA for this test process only.
    return SUCCEEDED(CoInitializeEx(NULL, COINIT_MULTITHREADED));
}

API void fixture_leave_unavailable(void) { CoUninitialize(); }

API void *fixture_create(void)
{
    if (FAILED(CoInitializeEx(NULL, COINIT_APARTMENTTHREADED))) return NULL;
    HWND host = CreateWindowExW(0, L"STATIC", L"Owned by host", WS_OVERLAPPEDWINDOW,
                                0, 0, 320, 240, NULL, NULL, GetModuleHandleW(NULL), NULL);
    if (!host) CoUninitialize();
    return host;
}

// Read back title, frame style and tracking bounds from the actual WebView window.
API int fixture_layout(void *window, int fixed, int min_w, int min_h, int max_w, int max_h,
                       int request_w, int request_h)
{
    (void)request_w;
    (void)request_h;
    HWND hwnd = window;
    wchar_t title[48];
    if (!hwnd || GetWindowThreadProcessId(hwnd, NULL) != GetCurrentThreadId()) return 0;
    if (!GetWindowTextW(hwnd, title, 48) || wcscmp(title, L"\u88c5\u7bb1 14")) return 0;
    LONG flags = GetWindowLongW(hwnd, GWL_STYLE) & (WS_THICKFRAME | WS_MAXIMIZEBOX);
    if (flags != (fixed ? 0 : (WS_THICKFRAME | WS_MAXIMIZEBOX))) return 0;
    MINMAXINFO limits = {0};
    SendMessageW(hwnd, WM_GETMINMAXINFO, 0, (LPARAM)&limits);
    return limits.ptMinTrackSize.x == min_w && limits.ptMinTrackSize.y == min_h &&
           limits.ptMaxTrackSize.x == max_w && limits.ptMaxTrackSize.y == max_h;
}

API int fixture_native_close(void *window)
{
    HWND hwnd = window;
    DWORD process = 0;
    if (!hwnd || GetWindowThreadProcessId(hwnd, &process) != GetCurrentThreadId() ||
        process != GetCurrentProcessId()) return 0;
    SendMessageW(hwnd, WM_CLOSE, 0, 0);
    return !IsWindow(hwnd);
}

API void fixture_pump(void)
{
    MSG msg;
    if (GetMessageW(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
}

API int fixture_destroy(void *host)
{
    int owned = IsWindow(host) && DestroyWindow(host);
    CoUninitialize();
    return owned;
}
#else
#include <gtk/gtk.h>
#define API __attribute__((visibility("default")))

API int fixture_enter_unavailable(void)
{
    return !g_getenv("DISPLAY") && !g_getenv("WAYLAND_DISPLAY");
}

API void fixture_leave_unavailable(void) {}

static unsigned destructions;

static void destroyed(GtkWidget *widget, gpointer data)
{
    (void)widget;
    (void)data;
    ++destructions;
}

API void *fixture_create(void)
{
    if (!gtk_init_check(NULL, NULL)) return NULL;
    GtkWidget *host = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    g_signal_connect(host, "destroy", G_CALLBACK(destroyed), NULL);
    return host;
}

API int fixture_layout(void *window, int fixed, int min_w, int min_h, int max_w, int max_h,
                       int request_w, int request_h)
{
    (void)min_w;
    (void)min_h;
    // GTK 3 exposes the size request but has no getter for GDK_HINT_MAX_SIZE.
    (void)max_w;
    (void)max_h;
    if (!window || !GTK_IS_WINDOW(window)) return 0;
    GtkWindow *view = GTK_WINDOW(window);
    if (g_strcmp0(gtk_window_get_title(view), "\xe8\xa3\x85\xe7\xae\xb1 14")) return 0;
    if (!!gtk_window_get_resizable(view) == !!fixed) return 0;
    int width, height;
    gtk_widget_get_size_request(GTK_WIDGET(view), &width, &height);
    return width == request_w && height == request_h;
}

API int fixture_native_close(void *window)
{
    if (!window || !GTK_IS_WINDOW(window)) return 0;
    gtk_widget_destroy(GTK_WIDGET(window));
    return 1;
}

API void fixture_pump(void) { g_main_context_iteration(NULL, TRUE); }

API int fixture_destroy(void *host)
{
    if (destructions) return 0;
    gtk_widget_destroy(host);
    return destructions == 1;
}
#endif
