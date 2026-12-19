#include <imgui.h>
#include <new>

#ifdef XL_SERVICE_BUILD_DLL
#define XL_EXPORT extern "C" __declspec(dllexport)
#else
#define XL_EXPORT extern "C" __attribute__((visibility("default")))
#endif

// Dear Bindings exposes the clipper methods but not its C++ constructor.
// Keep the allocation, constructor, End on early exit and free in one DLL.
XL_EXPORT void *xl_imgui_new_clipper()
{
    void *storage = ImGui::MemAlloc(sizeof(ImGuiListClipper));
    return storage ? new (storage) ImGuiListClipper() : nullptr;
}

XL_EXPORT void xl_imgui_delete_clipper(void *storage)
{
    if (!storage) return;
    static_cast<ImGuiListClipper *>(storage)->~ImGuiListClipper();
    ImGui::MemFree(storage);
}
