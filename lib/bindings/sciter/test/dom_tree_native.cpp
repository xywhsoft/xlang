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


static HELEMENT body(const ISciterAPI *api, HWINDOW window)
{
    const char page[] = "<html><head></head><body><div><b>Element</b></div></body></html>";
    if (!api->SciterLoadHtml(window, reinterpret_cast<LPCBYTE>(page), sizeof(page)-1, nullptr)) return nullptr;
    HELEMENT root = nullptr;
    if (api->SciterGetRootElement(window, &root) != SCDOM_OK || api->Sciter_UseElement(root) != SCDOM_OK)
        return nullptr;
    HELEMENT result = nullptr;
    unsigned count = 0;
    api->SciterGetChildrenCount(root, &count);
    for (unsigned i = 0; i < count; ++i) {
        HELEMENT child = nullptr;
        if (api->SciterGetNthChild(root, i, &child) != SCDOM_OK || api->Sciter_UseElement(child) != SCDOM_OK)
            continue;
        bool is_body = false;
        api->SciterGetElementTypeCB(child, read_tag, &is_body);
        if (is_body) { result = child; break; }
        api->Sciter_UnuseElement(child);
    }
    api->Sciter_UnuseElement(root);
    return result;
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

    HWINDOW first = api->SciterCreateWindow(flags, &bounds, nullptr, nullptr, nullptr);
    HWINDOW second = api->SciterCreateWindow(flags, &bounds, nullptr, nullptr, nullptr);
    if (!first || !second) return 20;
    HELEMENT a = body(api, first);
    HELEMENT b = body(api, second);
    if (!a || !b) return 21;
    HELEMENT child = nullptr;
    if (api->SciterGetNthChild(a, 0, &child) != SCDOM_OK || api->Sciter_UseElement(child) != SCDOM_OK) return 22;
    int rc = api->SciterInsertElement(child, b, 100);
    unsigned n1 = 0;
    unsigned n2 = 0;
    api->SciterGetChildrenCount(a, &n1);
    api->SciterGetChildrenCount(b, &n2);
    std::printf("cross-window SciterInsertElement %d %u %u\n", rc, n1, n2);
    HELEMENT inserted = nullptr;
    const int located = api->SciterGetNthChild(b, 1, &inserted);
    std::printf("same native handle %d %d\n", located, inserted == child);
    HNODE source = nullptr;
    HNODE target = nullptr;
    if (api->SciterNodeCastFromElement(child, &source) != SCDOM_OK || api->SciterNodeAddRef(source) != SCDOM_OK) return 23;
    if (api->SciterNodeCastFromElement(a, &target) != SCDOM_OK || api->SciterNodeAddRef(target) != SCDOM_OK) return 24;
    rc = api->SciterNodeInsert(target, NIT_APPEND, source);
    api->SciterGetChildrenCount(a, &n1);
    api->SciterGetChildrenCount(b, &n2);
    std::printf("cross-window SciterNodeInsert %d %u %u\n", rc, n1, n2);
    WCHAR note[] = {'n', 'o', 't', 'e', 0};
    HNODE comment = nullptr;
    if (api->SciterCreateCommentNode(note, 4, &comment) != SCDOM_OK || !comment) return 25;
    const int append = api->SciterNodeInsert(target, NIT_APPEND, comment);
    const int detach = api->SciterNodeRemove(comment, false);
    unsigned kind = 0;
    const int type = api->SciterNodeType(comment, &kind);
    const int reattach = api->SciterNodeInsert(target, NIT_APPEND, comment);
    std::printf("detached comment %d %d %d %u %d\n", append, detach, type, kind, reattach);
    api->SciterNodeRelease(comment);
    api->SciterNodeRelease(source);
    api->SciterNodeRelease(target);
    api->Sciter_UnuseElement(child);
    api->Sciter_UnuseElement(a);
    api->Sciter_UnuseElement(b);
#if defined(CLASSIC) && defined(_WIN32)
    DestroyWindow(second);
    DestroyWindow(first);
#elif defined(CLASSIC)
    gtk_widget_destroy(gtk_widget_get_toplevel(GTK_WIDGET(second)));
    gtk_widget_destroy(gtk_widget_get_toplevel(GTK_WIDGET(first)));
#else
    api->SciterWindowExec(second, SCITER_WINDOW_SET_STATE, SCITER_WINDOW_STATE_CLOSED, 1);
    api->SciterWindowExec(first, SCITER_WINDOW_SET_STATE, SCITER_WINDOW_STATE_CLOSED, 1);
#endif
    return 0;
}
