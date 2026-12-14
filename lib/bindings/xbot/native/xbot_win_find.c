#include "../include/xbot_win_find.h"
#include <xrt.h>
#include <string.h>

#define XBOT_FIND_TEXT_CAP 32768
#define XBOT_FIND_CLASS_CAP 256

typedef struct find_context {
    const xbot_win_find_query *query;
    const wchar_t *title;
    const wchar_t *class_name;
    wchar_t *text;
    xbot_win_find_result *results;
    size_t capacity, count, total;
    xbot_win_find_status status;
} find_context;

static int wide_equal(const wchar_t *a, const wchar_t *b) {
    while (*a && *a == *b) { ++a; ++b; }
    return *a == *b;
}

static xbot_win_find_status convert_filter(const char *input, wchar_t **out,
                                           DWORD *error) {
    size_t units = 0;
    *out = NULL;
    if (!input) return XBOT_WIN_FIND_OK;
    { xstrview text = {input, strlen(input)};
      if (!xrtUtf8Valid(text, NULL)) return XBOT_WIN_FIND_UTF8; }
    *out = (wchar_t *)xrtUtf8To16(input, &units);
    if (!*out) { *error = ERROR_NOT_ENOUGH_MEMORY; return XBOT_WIN_FIND_SYSTEM; }
    if (units > XBOT_FIND_TEXT_CAP - 2) {
        xrtFree(*out); *out = NULL; return XBOT_WIN_FIND_LIMIT;
    }
    return XBOT_WIN_FIND_OK;
}

static BOOL CALLBACK find_window(HWND hwnd, LPARAM param) {
    find_context *ctx = (find_context *)param;
    DWORD pid = 0, pid_again = 0;
    DWORD tid, tid_again;
    int n;
    wchar_t class_name[XBOT_FIND_CLASS_CAP];

    tid = GetWindowThreadProcessId(hwnd, &pid);
    if (!tid || !pid || (ctx->query->process_id && ctx->query->process_id != pid)) return TRUE;
    if (ctx->class_name) {
        n = GetClassNameW(hwnd, class_name, XBOT_FIND_CLASS_CAP);
        if (!n || !wide_equal(class_name, ctx->class_name)) return TRUE;
    }
    if (ctx->title) {
        ctx->text[0] = L'\0';
        SetLastError(0);
        n = GetWindowTextW(hwnd, ctx->text, XBOT_FIND_TEXT_CAP);
        if ((n == 0 && GetLastError() != 0) || n == XBOT_FIND_TEXT_CAP - 1) return TRUE;
        if (!wide_equal(ctx->text, ctx->title)) return TRUE;
    }
    tid_again = GetWindowThreadProcessId(hwnd, &pid_again);
    if (tid_again != tid || pid_again != pid) return TRUE;
    if (ctx->total == SIZE_MAX) { ctx->status = XBOT_WIN_FIND_LIMIT; return FALSE; }
    ++ctx->total;
    if (ctx->count < ctx->capacity) {
        ctx->results[ctx->count].hwnd = hwnd;
        ctx->results[ctx->count].process_id = pid;
        ctx->results[ctx->count].thread_id = tid;
        ++ctx->count;
    }
    return TRUE;
}

xbot_win_find_status xbot_win_find(const xbot_win_find_query *query,
                                  xbot_win_find_result *results, size_t capacity,
                                  size_t *count, size_t *total, DWORD *win32_error) {
    find_context ctx = {0};
    wchar_t *title = NULL, *class_name = NULL;
    DWORD error = 0;
    xbot_win_find_status status = XBOT_WIN_FIND_ARGUMENT;
    BOOL enumerated;
    if (win32_error) *win32_error = 0;
    if (count) *count = 0;
    if (total) *total = 0;
    if (!query || !count || !total || count == total || (capacity && !results)) return status;
    status = convert_filter(query->title_utf8, &title, &error);
    if (status != XBOT_WIN_FIND_OK) goto done;
    status = convert_filter(query->class_utf8, &class_name, &error);
    if (status != XBOT_WIN_FIND_OK) goto done;
    if (title) {
        ctx.text = (wchar_t *)xrtMalloc(XBOT_FIND_TEXT_CAP * sizeof(wchar_t));
        if (!ctx.text) { status = XBOT_WIN_FIND_SYSTEM; error = ERROR_NOT_ENOUGH_MEMORY; goto done; }
    }
    ctx.query = query; ctx.title = title; ctx.class_name = class_name;
    ctx.results = results; ctx.capacity = capacity; ctx.status = XBOT_WIN_FIND_OK;
    SetLastError(0);
    enumerated = EnumWindows(find_window, (LPARAM)&ctx);
    if (ctx.status != XBOT_WIN_FIND_OK) status = ctx.status;
    else if (!enumerated) { status = XBOT_WIN_FIND_SYSTEM; error = GetLastError(); }
    else { status = XBOT_WIN_FIND_OK; *count = ctx.count; *total = ctx.total; }
done:
    if (ctx.text) xrtFree(ctx.text);
    if (class_name) xrtFree(class_name);
    if (title) xrtFree(title);
    if (win32_error) *win32_error = error;
    return status;
}

uint64_t xbot_win_find_hwnd_to_u64(HWND hwnd) {
    return (uint64_t)(uintptr_t)hwnd;
}

int xbot_win_find_hwnd_from_u64(uint64_t value, HWND *hwnd) {
    if (!hwnd || !value || value > (uint64_t)UINTPTR_MAX) return 0;
    *hwnd = (HWND)(uintptr_t)value;
    return 1;
}
