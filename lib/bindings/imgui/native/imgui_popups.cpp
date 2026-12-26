#include <imgui.h>
#include <imgui_internal.h>

#ifdef XL_SERVICE_BUILD_DLL
#define XL_EXPORT extern "C" __declspec(dllexport)
#else
#define XL_EXPORT extern "C" __attribute__((visibility("default")))
#endif

// CloseCurrentPopup (including an automatic close by MenuItem) removes
// entries from OpenPopupStack before EndPopup unwinds BeginPopupStack.
// Opening a child in that interval would put it at the wrong level.
XL_EXPORT int xl_imgui_popup_level()
{
    ImGuiContext& g = *ImGui::GetCurrentContext();
    const int n = g.BeginPopupStack.Size;
    if (n > g.OpenPopupStack.Size) return 0;
    if (n == 0) return 1;
    const auto& opened = g.OpenPopupStack[n - 1];
    const auto& active = g.BeginPopupStack[n - 1];
    return opened.PopupId == active.PopupId && opened.Window == active.Window;
}

// Unlike ordinary popups, modals use their title as the native window key.
// Check the actual ImGui ID, including ### aliases, before entering Begin.
XL_EXPORT int xl_imgui_window_available(const char* title, int modal)
{
    ImGuiWindow* window = ImGui::FindWindowByName(title);
    // Begin reuses the first call's flags for the rest of this frame.
    if (!window || window->LastFrameActive != ImGui::GetFrameCount()) return 1;
    if (!modal) return (window->Flags & (ImGuiWindowFlags_Popup | ImGuiWindowFlags_ChildWindow)) == 0;
    if ((window->Flags & ImGuiWindowFlags_Modal) == 0) return 0;
    for (const auto& frame : ImGui::GetCurrentContext()->CurrentWindowStack)
        if (frame.Window == window) return 0;
    return 1;
}

// Match the pinned BeginChildEx name before Begin reuses another window's
// flags. Reopening the same child of the same parent is valid after EndChild.
XL_EXPORT int xl_imgui_child_available(const char* label, ImGuiID id)
{
    ImGuiContext& g = *ImGui::GetCurrentContext();
    const char* name;
    ImFormatStringToTempBuffer(&name, nullptr, "%s/%s_%08X", g.CurrentWindow->Name, label, id);
    ImGuiWindow* window = ImGui::FindWindowByName(name);
    if (!window || window->LastFrameActive != g.FrameCount) return 1;
    if (!(window->Flags & ImGuiWindowFlags_ChildWindow) || window->ParentWindow != g.CurrentWindow || window->ChildId != id) return 0;
    for (const auto& frame : g.CurrentWindowStack)
        if (frame.Window == window) return 0;
    return 1;
}
