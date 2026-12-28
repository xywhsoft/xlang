#include <dcimgui.h>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <cstring>

#ifdef XL_SERVICE_BUILD_DLL
#define XL_EXPORT extern "C" __declspec(dllexport)
#else
#define XL_EXPORT extern "C" __attribute__((visibility("default")))
#endif

XL_EXPORT ImGuiContext *xl_imgui_create()
{
    ImGuiContext *previous = ImGui_GetCurrentContext();
    ImGuiContext *context = ImGui_CreateContext(nullptr);
    if (context) {
        ImGui_SetCurrentContext(context);
        ImGuiIO *io = ImGui_GetIO();
        io->IniFilename = nullptr;
        io->LogFilename = nullptr;
#ifndef XL_IMGUI_DESKTOP
        ImFontAtlas_Build(io->Fonts);
#endif
    }
    ImGui_SetCurrentContext(previous);
    return context;
}

#ifdef XL_IMGUI_DESKTOP
extern "C" void xl_imgui_desktop_shutdown(ImGuiContext *context);
#endif

XL_EXPORT void xl_imgui_destroy(ImGuiContext *context)
{
#ifdef XL_IMGUI_DESKTOP
    xl_imgui_desktop_shutdown(context);
#endif
    if (context) ImGui_DestroyContext(context);
}

XL_EXPORT const char *xl_imgui_version() { return ImGui_GetVersion(); }

// Keep ownership on this side of the C runtime boundary. The xlang caller
// snapshots the updated text before releasing this one-call edit buffer.
XL_EXPORT void *xl_imgui_text_copy(const char *source, int capacity)
{
    if (!source || capacity < 1) return nullptr;
    size_t length = std::strlen(source);
    if (length >= static_cast<size_t>(capacity)) return nullptr;
    auto data = static_cast<char *>(std::malloc(capacity));
    if (data) std::memcpy(data, source, length + 1);
    return data;
}

XL_EXPORT void xl_imgui_text_free(void *data) { std::free(data); }

XL_EXPORT int xl_imgui_frame(ImGuiContext *context, float width, float height, float seconds)
{
    if (!std::isfinite(width) || !std::isfinite(height) || !std::isfinite(seconds) ||
        width <= 0 || height <= 0 || seconds <= 0) return 0;
    ImGui_SetCurrentContext(context);
    ImGuiIO *io = ImGui_GetIO();
    // The OpenGL backend manages dynamic atlas textures. Only an actual
    // CPU frame may opt into the legacy pre-built atlas in this profile.
    if (!io->Fonts->TexIsBuilt && !ImFontAtlas_Build(io->Fonts)) return 0;
    io->DisplaySize = ImVec2{width, height};
    io->DeltaTime = seconds;
    ImGui_NewFrame();
    return 1;
}

XL_EXPORT void xl_imgui_mouse(ImGuiContext *context, float x, float y)
{
    ImGui_SetCurrentContext(context);
    ImGuiIO_AddMousePosEvent(ImGui_GetIO(), x, y);
}

XL_EXPORT void xl_imgui_mouse_button(ImGuiContext *context, int button, int down)
{
    ImGui_SetCurrentContext(context);
    ImGuiIO_AddMouseButtonEvent(ImGui_GetIO(), button, down != 0);
}

XL_EXPORT int xl_imgui_begin(ImGuiContext *context, const char *name)
{
    ImGui_SetCurrentContext(context);
    ImGui_SetNextWindowSize(ImVec2{280, 160}, ImGuiCond_FirstUseEver);
    return ImGui_Begin(name, nullptr, 0);
}

XL_EXPORT void xl_imgui_text(ImGuiContext *context, const char *value)
{
    ImGui_SetCurrentContext(context);
    ImGui_TextUnformatted(value);
}

XL_EXPORT int xl_imgui_button(ImGuiContext *context, const char *label)
{
    ImGui_SetCurrentContext(context);
    return ImGui_Button(label);
}

XL_EXPORT void xl_imgui_end(ImGuiContext *context)
{
    ImGui_SetCurrentContext(context);
    ImGui_End();
}

XL_EXPORT ImDrawData *xl_imgui_render(ImGuiContext *context)
{
    ImGui_SetCurrentContext(context);
    ImGui_Render();
    return ImGui_GetDrawData();
}

// The draw list owns only a copied integer. Borrow the xlang trampoline for
// the synchronous traversal, even when a renderer replays a frame later.
using MarkerVisitor = int (*)(void *, int);
struct MarkerRun {
    ImGuiContext *context;
    MarkerVisitor visitor;
    void *user;
    int count;
};
static thread_local MarkerRun *current_markers;

static void draw_marker(const ImDrawList *list, const ImDrawCmd *cmd);

static int read_marker(const ImDrawList *list, const ImDrawCmd *cmd)
{
    if (cmd->UserCallback != draw_marker) return 0;
    const auto &buffer = list->_CallbacksDataBuf;
    const int offset = cmd->UserCallbackDataOffset;
    if (cmd->UserCallbackDataSize != int(sizeof(int)) || !buffer.Data ||
        buffer.Size < int(sizeof(int)) || buffer.Size > buffer.Capacity ||
        offset < 0 || offset > buffer.Size - int(sizeof(int)) ||
        cmd->UserCallbackData != buffer.Data + offset) return -1;
    // Raw callbacks may put an odd number of bytes before this marker.
    int id;
    std::memcpy(&id, cmd->UserCallbackData, sizeof(id));
    return id > 0 ? id : -1;
}

static void draw_marker(const ImDrawList *list, const ImDrawCmd *cmd)
{
    MarkerRun *run = current_markers;
    if (!run || run->count < 0 || ImGui_GetCurrentContext() != run->context) return;
    const int id = read_marker(list, cmd);
    if (id <= 0 || run->count == INT_MAX) {
        run->count = -1;
        return;
    }
    // Do not dispatch unrelated raw callback replays during the visitor.
    current_markers = nullptr;
    int ok = run->visitor(run->user, id);
    ImGui_SetCurrentContext(run->context);
    current_markers = run;
    run->count = ok ? run->count + 1 : -1;
}

XL_EXPORT int xl_imgui_add_marker(int id)
{
    ImDrawList *list = ImGui_GetWindowDrawList();
    if (id <= 0 || !list || list->CmdBuffer.Size < 1 ||
        list->_CallbacksDataBuf.Size > INT_MAX - int(sizeof(id))) return 0;
    ImDrawList_AddCallbackEx(list, draw_marker, &id, sizeof(id));
    return 1;
}

XL_EXPORT int xl_imgui_marker_id(const ImDrawData *frame, int index, int command)
{
    if (!frame || !frame->Valid || index < 0 || index >= frame->CmdListsCount ||
        index >= frame->CmdLists.Size || frame->CmdLists.Size > frame->CmdLists.Capacity ||
        !frame->CmdLists.Data) return -1;
    const ImDrawList *list = frame->CmdLists.Data[index];
    if (!list || !list->CmdBuffer.Data || command < 0 || command >= list->CmdBuffer.Size ||
        list->CmdBuffer.Size > list->CmdBuffer.Capacity) return -1;
    return read_marker(list, &list->CmdBuffer.Data[command]);
}

#ifdef XL_IMGUI_DESKTOP
extern "C" int xl_imgui_desktop_draw(ImGuiContext *, float, float, float);
#endif

XL_EXPORT int xl_imgui_visit_markers(void *handle, int desktop, float r, float g, float b,
                                     MarkerVisitor visitor, void *user)
{
    auto *context = static_cast<ImGuiContext *>(handle);
    if (!context || !visitor || current_markers) return -1;
    ImGui_SetCurrentContext(context);
    const ImDrawData *frame = ImGui_GetDrawData();
    if (!frame || !frame->Valid) return -1;
    MarkerRun run{context, visitor, user, 0};
    current_markers = &run;
    if (desktop) {
#ifdef XL_IMGUI_DESKTOP
        if (!xl_imgui_desktop_draw(context, r, g, b)) run.count = -1;
#else
        (void)r; (void)g; (void)b;
        run.count = -1;
#endif
    } else {
        // CPU inspection must never invoke an arbitrary renderer callback.
        for (int i = 0; i < frame->CmdListsCount && run.count >= 0; ++i) {
            const ImDrawList *list = frame->CmdLists.Data[i];
            for (int j = 0; j < list->CmdBuffer.Size && run.count >= 0; ++j) {
                const ImDrawCmd *cmd = &list->CmdBuffer.Data[j];
                if (cmd->UserCallback == draw_marker) draw_marker(list, cmd);
            }
        }
    }
    current_markers = nullptr;
    return run.count;
}

XL_EXPORT int xl_imgui_lists(const ImDrawData *data) { return data ? data->CmdListsCount : 0; }
XL_EXPORT int xl_imgui_vertices(const ImDrawData *data) { return data ? data->TotalVtxCount : 0; }
XL_EXPORT int xl_imgui_indices(const ImDrawData *data) { return data ? data->TotalIdxCount : 0; }
