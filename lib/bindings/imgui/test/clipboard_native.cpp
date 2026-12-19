// Exercise allocation rollback without accessing the host clipboard.
#include <dcimgui.h>
#include <cassert>
#include <cstdlib>
#include <cstring>
#include <cstdio>

static char identity;
static ImGuiPlatformIO platform{};
static bool refuse;
static int writes;

static ImGuiContext *test_context() { return reinterpret_cast<ImGuiContext *>(&identity); }
static ImGuiPlatformIO *test_platform() { return &platform; }
static const char *original_read(ImGuiContext *) { return "previous"; }
static void original_write(ImGuiContext *, const char *) { ++writes; }
static void *allocate(size_t n) { return refuse ? nullptr : std::malloc(n); }

#define ImGui_GetCurrentContext test_context
#define ImGui_GetPlatformIO test_platform
#define XL_IMGUI_CLIPBOARD_ALLOCATE allocate
#include "../native/imgui_clipboard.cpp"

int main()
{
    auto context = test_context();
    platform.Platform_GetClipboardTextFn = original_read;
    platform.Platform_SetClipboardTextFn = original_write;
    platform.Platform_ClipboardUserData = context;
    refuse = true;
    assert(!xl_imgui_clipboard_push("fail"));
    assert(!current && platform.Platform_GetClipboardTextFn == original_read);
    assert(platform.Platform_SetClipboardTextFn == original_write);
    refuse = false;
    auto first = xl_imgui_clipboard_push("prefix:value");
    assert(first && platform.Platform_ClipboardUserData == context);
    auto get = platform.Platform_GetClipboardTextFn;
    auto set = platform.Platform_SetClipboardTextFn;
    set(context, get(context) + 7);
    assert(!std::strcmp(get(context), "value"));
    refuse = true;
    assert(!xl_imgui_clipboard_push("nested failure"));
    assert(!std::strcmp(get(context), "value"));
    refuse = false;
    auto second = xl_imgui_clipboard_push("original");
    assert(second && !std::strcmp(get(context), "original"));
    refuse = true;
    set(context, "discarded");
    refuse = false;
    set(context, "still discarded");
    assert(!std::strcmp(get(context), "original"));
    assert(!xl_imgui_clipboard_result(second));
    xl_imgui_clipboard_pop(second);
    assert(!std::strcmp(xl_imgui_clipboard_result(first), "value"));
    set(context, nullptr);
    assert(!std::strcmp(get(context), ""));
    xl_imgui_clipboard_pop(first);
    assert(!current && !writes && platform.Platform_ClipboardUserData == context);
    assert(platform.Platform_GetClipboardTextFn == original_read);
    assert(platform.Platform_SetClipboardTextFn == original_write);
    assert(!std::strcmp(get(context), ""));
    set(context, "late");
    assert(!writes);
    std::puts("ImGui clipboard ownership and allocation rollback ok");
}
