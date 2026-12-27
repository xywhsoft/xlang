// Only the C ABI crosses this file. All paths and diagnostics returned to
// xlang are UTF-8. Keep the invoking process independent of the SDK DLL.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "xlc.h"

typedef XLC_Context *(*CreateContext)(const XLC_ContextOptions *);
typedef void (*DestroyContext)(XLC_Context *);
typedef int (*ContextPath)(XLC_Context *, const char *);
typedef int (*PlainCheck)(XLC_Context *, const char *, int);
typedef int (*Overlay)(XLC_Context *, const char *, const char *, size_t);
typedef const char *(*LastError)(XLC_Context *);

static char message[4096];

// Load only the SDK selected by the caller, including its own dependencies.
static HMODULE open_compiler(const char *path)
{
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, NULL, 0);
    if (n < 4)
        return NULL;
    WCHAR *wide = (WCHAR *)HeapAlloc(GetProcessHeap(), 0, (size_t)n * sizeof(WCHAR));
    if (!wide)
        return NULL;
    HMODULE module = NULL;
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, wide, n))
        module = LoadLibraryExW(wide, NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
    HeapFree(GetProcessHeap(), 0, wide);
    return module;
}

const char *lens_error(void)
{
    return message;
}

// A failed type check still produces a report. Only setup failures return -1.
// Called synchronously on the CLI thread with one SDK per invocation.
int lens_index(const char *dll, const char *folder, const char *entry,
               const char *target, const char *text, const char *report, int with_index)
{
    message[0] = 0;
    static HMODULE lib = NULL;
    if (!lib) lib = open_compiler(dll);
    if (!lib) {
        snprintf(message, sizeof(message), "Cannot load xlc.dll (Windows %lu)", GetLastError());
        return -1;
    }
    CreateContext create = (CreateContext)GetProcAddress(lib, "xlcCreateContext");
    DestroyContext destroy = (DestroyContext)GetProcAddress(lib, "xlcDestroyContext");
    ContextPath work = (ContextPath)GetProcAddress(lib, "xlcSetWorkDir");
    ContextPath add = (ContextPath)GetProcAddress(lib, "xlcAddSourceFile");
    Overlay overlay = (Overlay)GetProcAddress(lib, "xlcSetSourceOverlay");
    ContextPath check = (ContextPath)GetProcAddress(lib, "xlcCheckWithIndex");
    PlainCheck plain = (PlainCheck)GetProcAddress(lib, "xlcCheck");
    LastError error = (LastError)GetProcAddress(lib, "xlcGetLastError");
    int result = -1;
    if (!create || !destroy || !work || !add || !overlay || !check || !plain || !error) {
        snprintf(message, sizeof(message), "Missing xlc entry point");
    } else {
        XLC_Context *ctx = create(NULL);
        if (ctx) {
            if (work(ctx, folder) && add(ctx, entry) &&
                (!target[0] || overlay(ctx, target, text, strlen(text))))
                result = with_index ? check(ctx, report) : plain(ctx, report, 1);
            const char *detail = error(ctx);
            if (detail && *detail)
                snprintf(message, sizeof(message), "%s", detail);
            destroy(ctx);
        } else {
            snprintf(message, sizeof(message), "xlcCreateContext failed");
        }
    }
    // xlc owns runtime TLS and exit callbacks. Keep its code resident until
    // process shutdown, after the last native thread has retired.
    return result;
}
