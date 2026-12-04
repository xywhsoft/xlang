#include <stdint.h>
#include <windows.h>

static const wchar_t sample_class[] = L"XlangOpLessonWindow";

static void paint_sample(HWND window, HDC target)
{
    RECT client;
    RECT swatch = {2, 1, 5, 3};
    HBRUSH brush;

    if (!GetClientRect(window, &client))
        return;
    FillRect(target, &client, (HBRUSH)GetStockObject(BLACK_BRUSH));
    brush = CreateSolidBrush(RGB(0xD0, 0x40, 0x20));
    if (brush) {
        FillRect(target, &swatch, brush);
        DeleteObject(brush);
    }
}

static LRESULT CALLBACK sample_window_proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
    if (message == WM_PAINT) {
        PAINTSTRUCT paint;
        HDC target = BeginPaint(window, &paint);
        paint_sample(window, target);
        EndPaint(window, &paint);
        return 0;
    }
    if (message == WM_PRINT || message == WM_PRINTCLIENT) {
        paint_sample(window, (HDC)wparam);
        return 0;
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

long long op_lesson_create_window(long long for_capture)
{
    HINSTANCE instance = GetModuleHandleW(NULL);
    WNDCLASSW description = {0};
    HWND window;

    description.hInstance = instance;
    description.lpfnWndProc = sample_window_proc;
    description.lpszClassName = sample_class;
    if (!RegisterClassW(&description))
        return 0;
    window = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, sample_class, L"Color sample",
                             WS_POPUP, 23, 31, 8, 6, NULL, NULL, instance, NULL);
    if (!window) {
        UnregisterClassW(sample_class, instance);
        return 0;
    }
    if (for_capture) {
        ShowWindow(window, SW_SHOWNOACTIVATE);
        UpdateWindow(window);
    }
    return (long long)(intptr_t)window;
}

long long op_lesson_destroy_window(long long handle)
{
    if (!DestroyWindow((HWND)(intptr_t)handle))
        return 0;
    return UnregisterClassW(sample_class, GetModuleHandleW(NULL)) != 0;
}

long long op_lesson_take_character(long long handle)
{
    MSG message;
    if (!PeekMessageW(&message, (HWND)(intptr_t)handle, WM_CHAR, WM_CHAR, PM_REMOVE))
        return -1;
    return (long long)message.wParam;
}

long long op_lesson_take_mouse_position(long long handle)
{
    MSG message;
    if (!PeekMessageW(&message, (HWND)(intptr_t)handle, WM_MOUSEMOVE, WM_MOUSEMOVE, PM_REMOVE))
        return -1;
    return (long long)(uint32_t)message.lParam;
}
