#include <dcimgui.h>
#include <cstdlib>
#include <cstring>
#include <new>

#ifndef XL_IMGUI_CLIPBOARD_ALLOCATE
#define XL_IMGUI_CLIPBOARD_ALLOCATE std::malloc
#endif

#ifdef XL_SERVICE_BUILD_DLL
#define XL_EXPORT extern "C" __declspec(dllexport)
#else
#define XL_EXPORT extern "C" __attribute__((visibility("default")))
#endif

namespace {
using GetText = const char *(*)(ImGuiContext *);
using SetText = void (*)(ImGuiContext *, const char *);

// ImGui invokes these callbacks synchronously on the GUI thread. Keep a
// separate stack for each thread so a second context can run inside a scope.
struct Clipboard {
    Clipboard *previous;
    ImGuiContext *context;
    ImGuiPlatformIO *platform;
    GetText get;
    SetText set;
    char *text;
    bool failed;
};

thread_local Clipboard *current = nullptr;

Clipboard *lookup(ImGuiContext *context)
{
    for (auto item = current; item; item = item->previous)
        if (item->context == context) return item;
    return nullptr;
}

const char *read_text(ImGuiContext *context)
{
    auto item = lookup(context);
    return item ? item->text : "";
}

void write_text(ImGuiContext *context, const char *text)
{
    auto item = lookup(context);
    if (!item || item->failed) return;
    // The source may be the old clipboard itself or a slice into it.
    if (!text) text = "";
    auto length = std::strlen(text) + 1;
    auto copy = static_cast<char *>(XL_IMGUI_CLIPBOARD_ALLOCATE(length));
    if (!copy) {
        item->failed = true;
        return;
    }
    std::memcpy(copy, text, length);
    std::free(item->text);
    item->text = copy;
}
}

XL_EXPORT void *xl_imgui_clipboard_push(const char *initial)
{
    auto context = ImGui_GetCurrentContext();
    if (!context || !initial) return nullptr;
    auto platform = ImGui_GetPlatformIO();
    auto item = new (std::nothrow) Clipboard{
        current, context, platform, platform->Platform_GetClipboardTextFn,
        platform->Platform_SetClipboardTextFn, nullptr, false};
    if (!item) return nullptr;
    current = item;
    write_text(context, initial);
    if (item->failed) {
        current = item->previous;
        delete item;
        return nullptr;
    }
    // Leave Platform_ClipboardUserData untouched, including on GLFW.
    platform->Platform_GetClipboardTextFn = read_text;
    platform->Platform_SetClipboardTextFn = write_text;
    return item;
}

XL_EXPORT const char *xl_imgui_clipboard_result(void *handle)
{
    auto item = static_cast<Clipboard *>(handle);
    return item && !item->failed ? item->text : nullptr;
}

XL_EXPORT void xl_imgui_clipboard_pop(void *handle)
{
    auto item = static_cast<Clipboard *>(handle);
    if (!item || item != current) return;
    item->platform->Platform_GetClipboardTextFn = item->get;
    item->platform->Platform_SetClipboardTextFn = item->set;
    current = item->previous;
    std::free(item->text);
    delete item;
}
