#include "../include/imgui_widgets.h"
#include "imgui_text_storage.h"

#ifdef XL_SERVICE_BUILD_DLL
#define XL_EXPORT extern "C" __declspec(dllexport)
#else
#define XL_EXPORT extern "C" __attribute__((visibility("default")))
#endif

namespace {
struct Edit {
    XlImGuiInput input;
    TextStorage *storage;
    bool failed;
};

int handle_event(ImGuiInputTextCallbackData *event)
{
    auto edit = static_cast<Edit *>(event->UserData);
    if (event->EventFlag != ImGuiInputTextFlags_CallbackResize) {
        event->UserData = &edit->input;
        int status = xl_imgui_input_event(event);
        event->UserData = edit;
        return status;
    }

    if (!text_storage_resize(edit->storage, event)) edit->failed = true;
    return 0;
}
}

XL_EXPORT void *xl_imgui_dynamic_new(const char *value)
{
    return text_storage_new(value);
}

XL_EXPORT const char *xl_imgui_dynamic_value(void *storage)
{
    return static_cast<TextStorage *>(storage)->value;
}

XL_EXPORT void xl_imgui_dynamic_free(void *handle)
{
    text_storage_free(static_cast<TextStorage *>(handle));
}

XL_EXPORT int xl_imgui_edit_dynamic(const char *label, const char *hint, void *storage, bool multiline,
                                    ImVec2 size, int flags, XlImGuiHandler fn, void *data)
{
    auto buffer = static_cast<TextStorage *>(storage);
    Edit edit = {{fn, data, ImGui_GetCurrentContext()}, buffer, false};
    bool accepted = xl_imgui_input_callback(label, hint, buffer->value, buffer->capacity, multiline, size,
                                            flags | ImGuiInputTextFlags_CallbackResize, handle_event, &edit);
    return edit.failed ? -1 : static_cast<int>(accepted);
}
