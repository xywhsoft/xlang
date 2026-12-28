#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

// Exercise both paths without a GUI or a replacement global allocator.
static int fail_alloc, calls, live;

static void *reserve(size_t n)
{
    if (fail_alloc) return NULL;
    void *p = malloc(n);
    if (p) ++live;
    return p;
}

static void release(void *p)
{
    if (p) --live;
    free(p);
}

#define malloc reserve
#define free release
#include "../include/imgui_widgets.h"
#undef free
#undef malloc

static ImU64 original[] = {7, 9007199254740993ULL, 11};

static void edit(const char *label, ImGuiDataType type, void *values, int count)
{
    assert(!strcmp(label, "Confirm"));
    assert(type == ImGuiDataType_U64 && count == 3);
    assert(live == 1 && values != original && !memcmp(values, original, sizeof(original)));
    ++((ImU64 *)values)[1];
    ++calls;
}

bool ImGui_DragScalarNEx(const char *label, ImGuiDataType type, void *values, int count,
                         float speed, const void *low, const void *high,
                         const char *format, ImGuiSliderFlags flags)
{
    assert(speed == 0.25f && *(const ImU64 *)low == 1 && *(const ImU64 *)high == 9007199254741001ULL);
    assert(!format && flags == ImGuiSliderFlags_NoInput);
    edit(label, type, values, count);
    return true;
}

bool ImGui_InputScalarNEx(const char *label, ImGuiDataType type, void *values, int count,
                          const void *step, const void *fast, const char *format, ImGuiInputTextFlags flags)
{
    assert(!step && !fast && !format && !flags);
    edit(label, type, values, count);
    return true;
}

static void *drag(const ImU64 *src, int count)
{
    return xl_imgui_drag_group_U64("Confirm", src, count, 0.25f, 1, 9007199254741001ULL,
                                   ImGuiSliderFlags_NoInput);
}

int main(void)
{
    assert(!drag(NULL, 1) && !drag(original, 0) && !drag(original, -1) && !drag(original, INT_MAX));
    for (int i = 0; i < 64; ++i) {
        fail_alloc = 1;
        assert(!drag(original, 3));
        assert(!xl_imgui_components_U64("Confirm", original, 3, 0, 0, 0));
        assert(calls == i && !live);

        fail_alloc = 0;
        void *values = i % 2 ? drag(original, 3) : xl_imgui_components_U64("Confirm", original, 3, 0, 0, 0);
        assert(values && calls == i + 1 && live == 1);
        assert(xl_imgui_component_U64(values, 1) == 9007199254740994ULL);
        assert(original[1] == 9007199254740993ULL);
        xl_imgui_components_free(values);
        assert(!live);
    }
    puts("ImGui drag and input allocation recovery ok");
}
