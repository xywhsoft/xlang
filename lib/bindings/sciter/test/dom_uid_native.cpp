#include <cstdint>
#include "sciter-x-api.h"
#include <cstdio>
#include <cstring>
#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#ifdef CLASSIC
#include <gtk/gtk.h>
#endif
#endif

static void SC_CALLBACK read_tag(LPCSTR value, UINT length, LPVOID user)
{
    *static_cast<bool *>(user) = length == 4 && std::memcmp(value, "body", 4) == 0;
}

int main(int argc, char **argv)
{
    if (argc != 2) return 10;
#if !defined(_WIN32) && defined(CLASSIC)
    if (!gtk_init_check(nullptr, nullptr)) return 11;
#endif
#ifdef _WIN32
    HMODULE library = LoadLibraryA(argv[1]);
    if (!library) return 12;
    FARPROC symbol = GetProcAddress(library, "SciterAPI");
#else
    void *library = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL | RTLD_DEEPBIND);
    if (!library) return 12;
    void *symbol = dlsym(library, "SciterAPI");
#endif
    if (!symbol) return 13;
    const ISciterAPI *api = nullptr;
    ISciterAPI * (SCAPI * entry)() = nullptr;
    static_assert(sizeof(entry) == sizeof(symbol));
    std::memcpy(&entry, &symbol, sizeof(entry));
    api = entry();
    if (!api) return 14;
    RECT bounds = {0, 0, 320, 240};
    UINT flags = SW_MAIN;
#ifdef CLASSIC
    flags |= SW_TITLEBAR | SW_RESIZEABLE | SW_CONTROLS;
#endif
    HWINDOW window = api->SciterCreateWindow(flags, &bounds, nullptr, nullptr, nullptr);
    if (!window) return 15;
    static const char page[] = "<html><head></head><body><p>uid</p></body></html>";
    if (!api->SciterLoadHtml(window, reinterpret_cast<LPCBYTE>(page), sizeof(page) - 1, nullptr)) return 16;
    HELEMENT root = nullptr;
    UINT count = 0;
    if (api->SciterGetRootElement(window, &root) != SCDOM_OK || !root) return 17;
    if (api->Sciter_UseElement(root) != SCDOM_OK || api->SciterGetChildrenCount(root, &count) != SCDOM_OK) return 18;
    HELEMENT paragraph = nullptr;
    for (UINT i = 0; i < count; ++i) {
        HELEMENT child = nullptr;
        if (api->SciterGetNthChild(root, i, &child) != SCDOM_OK || !child) return 19;
        if (api->Sciter_UseElement(child) != SCDOM_OK) return 20;
        bool body = false;
        if (api->SciterGetElementTypeCB(child, read_tag, &body) != SCDOM_OK) return 21;
        if (body) {
            if (api->SciterGetNthChild(child, 0, &paragraph) != SCDOM_OK || !paragraph) return 22;
            if (api->Sciter_UseElement(paragraph) != SCDOM_OK) return 23;
        }
        api->Sciter_UnuseElement(child);
        if (paragraph) break;
    }
    UINT uid = 0;
    if (!paragraph || api->SciterGetElementUID(paragraph, &uid) != SCDOM_OK || !uid) return 24;
    HELEMENT found = nullptr;
    int status = api->SciterGetElementByUID(window, uid, &found);
    std::printf("SDK UID status %d found %d\n", status, found != nullptr);
    api->Sciter_UnuseElement(paragraph);
    api->Sciter_UnuseElement(root);
#ifdef _WIN32
    if (status != SCDOM_OK || found != paragraph) return 25;
#else
    if (status != SCDOM_OPERATION_FAILED || found) return 25;
#endif
#if defined(CLASSIC) && defined(_WIN32)
    DestroyWindow(window);
#elif defined(CLASSIC)
    gtk_widget_destroy(gtk_widget_get_toplevel(GTK_WIDGET(window)));
#else
    api->SciterWindowExec(window, SCITER_WINDOW_SET_STATE, SCITER_WINDOW_STATE_CLOSED, 1);
#endif
    return 0;
}
