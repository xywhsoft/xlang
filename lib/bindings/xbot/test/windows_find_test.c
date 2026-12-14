/* Hidden owned fixtures only: no activation, input, or user window changes. */
#include "../include/xbot_win_find.h"
#include <stdio.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); goto cleanup; } } while (0)

static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    return DefWindowProcW(h, m, w, l);
}

int main(void) {
    WNDCLASSW wc = {0};
    wchar_t cls[80];
    char cls8[80];
    HWND a = NULL, b = NULL, c = NULL, child = NULL, roundtrip = NULL;
    HINSTANCE instance = GetModuleHandleW(NULL);
    xbot_win_find_query q = {0};
    xbot_win_find_result out[3];
    size_t count, total;
    DWORD err;
    uint64_t number;
    char *long_filter = NULL;
    int registered = 0, result = 1;

    CHECK(swprintf(cls, 80, L"xbot_find_%lu_%lu", (unsigned long)GetCurrentProcessId(), (unsigned long)GetCurrentThreadId()) > 0);
    CHECK(WideCharToMultiByte(CP_UTF8, 0, cls, -1, cls8, (int)sizeof(cls8), NULL, NULL) > 0);
    wc.lpfnWndProc = proc; wc.hInstance = instance; wc.lpszClassName = cls;
    CHECK(RegisterClassW(&wc)); registered = 1;
    a = CreateWindowExW(0, cls, L"\x7a97\x53e3\x00c9 Case \xd83d\xde00", WS_OVERLAPPED, 0, 0, 30, 30, NULL, NULL, instance, NULL);
    b = CreateWindowExW(0, cls, L"\x7a97\x53e3\x00c9 Case \xd83d\xde00", WS_OVERLAPPED, 0, 0, 30, 30, NULL, NULL, instance, NULL);
    c = CreateWindowExW(0, cls, L"", WS_OVERLAPPED, 0, 0, 30, 30, NULL, NULL, instance, NULL);
    CHECK(a && b && c);
    child = CreateWindowExW(0, cls, L"child", WS_CHILD, 0, 0, 10, 10, a, NULL, instance, NULL);
    CHECK(child);
    q.class_utf8 = cls8; q.process_id = GetCurrentProcessId();
    CHECK(xbot_win_find(&q, out, 3, &count, &total, &err) == XBOT_WIN_FIND_OK && count == 3 && total == 3 && err == 0);
    q.title_utf8 = "\xe7\xaa\x97\xe5\x8f\xa3\xc3\x89 Case \xf0\x9f\x98\x80";
    CHECK(xbot_win_find(&q, out, 1, &count, &total, &err) == XBOT_WIN_FIND_OK && count == 1 && total == 2);
    CHECK((out[0].hwnd == a || out[0].hwnd == b) && out[0].process_id == q.process_id && out[0].thread_id == GetCurrentThreadId());
    CHECK(xbot_win_find(&q, NULL, 0, &count, &total, &err) == XBOT_WIN_FIND_OK && count == 0 && total == 2);
    q.title_utf8 = "\xe7\xaa\x97\xe5\x8f\xa3\xc3\xa9 Case \xf0\x9f\x98\x80";
    CHECK(xbot_win_find(&q, out, 3, &count, &total, &err) == XBOT_WIN_FIND_OK && total == 0);
    q.title_utf8 = "\xe7\xaa\x97\xe5\x8f\xa3\xc3\x89 case \xf0\x9f\x98\x80";
    CHECK(xbot_win_find(&q, out, 3, &count, &total, &err) == XBOT_WIN_FIND_OK && total == 0);
    q.title_utf8 = "";
    CHECK(xbot_win_find(&q, out, 3, &count, &total, &err) == XBOT_WIN_FIND_OK && total == 1 && out[0].hwnd == c);
    q.title_utf8 = "child";
    CHECK(xbot_win_find(&q, out, 3, &count, &total, &err) == XBOT_WIN_FIND_OK && total == 0);
    q.title_utf8 = NULL; q.class_utf8 = "not_xbot_find_class";
    CHECK(xbot_win_find(&q, out, 3, &count, &total, &err) == XBOT_WIN_FIND_OK && total == 0);
    q.class_utf8 = cls8; q.process_id = 0;
    CHECK(xbot_win_find(&q, out, 3, &count, &total, &err) == XBOT_WIN_FIND_OK && total == 3);
    q.process_id = 0xffffffffu;
    CHECK(xbot_win_find(&q, out, 3, &count, &total, &err) == XBOT_WIN_FIND_OK && total == 0);
    q.process_id = GetCurrentProcessId(); q.title_utf8 = "\xc0\x80";
    count = total = 9;
    CHECK(xbot_win_find(&q, out, 3, &count, &total, &err) == XBOT_WIN_FIND_UTF8 && count == 0 && total == 0);
    q.title_utf8 = NULL; q.class_utf8 = "\xed\xa0\x80";
    CHECK(xbot_win_find(&q, out, 3, &count, &total, &err) == XBOT_WIN_FIND_UTF8);
    q.class_utf8 = cls8;
    long_filter = (char *)HeapAlloc(GetProcessHeap(), 0, 32768);
    CHECK(long_filter);
    memset(long_filter, 'a', 32767); long_filter[32767] = 0;
    q.title_utf8 = long_filter;
    CHECK(xbot_win_find(&q, out, 3, &count, &total, &err) == XBOT_WIN_FIND_LIMIT && count == 0 && total == 0);
    long_filter[32766] = 0;
    CHECK(xbot_win_find(&q, out, 3, &count, &total, &err) == XBOT_WIN_FIND_OK && total == 0);
    q.title_utf8 = NULL;
    CHECK(xbot_win_find(&q, NULL, 1, &count, &total, &err) == XBOT_WIN_FIND_ARGUMENT);
    CHECK(xbot_win_find(NULL, out, 3, &count, &total, &err) == XBOT_WIN_FIND_ARGUMENT);
    CHECK(xbot_win_find(&q, out, 3, &count, &count, &err) == XBOT_WIN_FIND_ARGUMENT);
    number = xbot_win_find_hwnd_to_u64(a);
    CHECK(number && xbot_win_find_hwnd_from_u64(number, &roundtrip) && roundtrip == a);
    CHECK(!xbot_win_find_hwnd_from_u64(0, &roundtrip) && roundtrip == a);
    CHECK(!xbot_win_find_hwnd_from_u64(number, NULL));
    if (sizeof(uintptr_t) < sizeof(uint64_t)) CHECK(!xbot_win_find_hwnd_from_u64(UINT64_MAX, &roundtrip) && roundtrip == a);
    CHECK(DestroyWindow(b)); b = NULL;
    CHECK(xbot_win_find(&q, out, 3, &count, &total, &err) == XBOT_WIN_FIND_OK && total == 2);
    result = 0;
cleanup:
    if (long_filter) HeapFree(GetProcessHeap(), 0, long_filter);
    if (child) DestroyWindow(child);
    if (a) DestroyWindow(a);
    if (b) DestroyWindow(b);
    if (c) DestroyWindow(c);
    if (registered) UnregisterClassW(cls, instance);
    if (!result) puts("windows_find_test: ok");
    return result;
}
