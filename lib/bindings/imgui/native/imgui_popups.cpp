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
    if (!modal) return (window->Flags & ImGuiWindowFlags_Popup) == 0;
    if ((window->Flags & ImGuiWindowFlags_Modal) == 0) return 0;
    for (const auto& frame : ImGui::GetCurrentContext()->CurrentWindowStack)
        if (frame.Window == window) return 0;
    return 1;
}
