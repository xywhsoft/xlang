#include <dcimgui.h>
#include <cmath>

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
        ImFontAtlas_Build(io->Fonts);
    }
    ImGui_SetCurrentContext(previous);
    return context;
}

XL_EXPORT void xl_imgui_destroy(ImGuiContext *context)
{
    if (context) ImGui_DestroyContext(context);
}

XL_EXPORT const char *xl_imgui_version() { return ImGui_GetVersion(); }

XL_EXPORT int xl_imgui_frame(ImGuiContext *context, float width, float height, float seconds)
{
    if (!std::isfinite(width) || !std::isfinite(height) || !std::isfinite(seconds) ||
        width <= 0 || height <= 0 || seconds <= 0) return 0;
    ImGui_SetCurrentContext(context);
    ImGuiIO *io = ImGui_GetIO();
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

XL_EXPORT int xl_imgui_lists(const ImDrawData *data) { return data ? data->CmdListsCount : 0; }
XL_EXPORT int xl_imgui_vertices(const ImDrawData *data) { return data ? data->TotalVtxCount : 0; }
XL_EXPORT int xl_imgui_indices(const ImDrawData *data) { return data ? data->TotalIdxCount : 0; }
