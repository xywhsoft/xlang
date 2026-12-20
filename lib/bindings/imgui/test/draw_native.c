#include <assert.h>
#include <math.h>
#include <stdio.h>
#include "../include/imgui_widgets.h"

static void no_call(const ImDrawList *list, const ImDrawCmd *command)
{
    (void)list;
    (void)command;
    assert(0);
}

int main(void)
{
    ImDrawCmd command = {0};
    ImDrawList list = {0};
    ImDrawList *lists[] = { &list };
    ImDrawData data = {0};
    data.Valid = true;
    data.DisplayPos = (ImVec2){2, 10};
    data.DisplaySize = (ImVec2){200, 100};
    data.FramebufferScale = (ImVec2){2, 1.5f};
    data.CmdListsCount = data.CmdLists.Size = 1;
    data.CmdLists.Data = lists;
    list.CmdBuffer.Size = 1;
    list.CmdBuffer.Data = &command;
    list.IdxBuffer.Size = 9;
    list.VtxBuffer.Size = 500;
    command.ClipRect = (ImVec4){3.75f, 11.5f, 158.3f, 1000};
    command.IdxOffset = 3;
    command.VtxOffset = 46;
    command.ElemCount = 6;

    unsigned first, base, count;
    int flag, l, t, r, b;
    assert(xl_imgui_command_count(&data, 0) == 1);
    assert(xl_imgui_command_count(&data, -1) == -1);
    assert(xl_imgui_command_count(&data, 1) == -1);
    assert(xl_imgui_command_range(&data, 0, 0, &first, &base, &count, &flag));
    assert(first == 3 && base == 46 && count == 6 && !flag);
    assert(xl_imgui_command_clip(&data, 0, 0, &l, &t, &r, &b));
    assert(l == 3 && t == 2 && r == 313 && b == 150);
    command.ClipRect.z = command.ClipRect.x;
    assert(xl_imgui_command_clip(&data, 0, 0, &l, &t, &r, &b) && l == r);
    command.ClipRect.x = NAN;
    assert(!xl_imgui_command_clip(&data, 0, 0, &l, &t, &r, &b));
    assert(!xl_imgui_command_range(&data, 0, 1, &first, &base, &count, &flag));
    command.IdxOffset = UINT_MAX;
    assert(!xl_imgui_command_range(&data, 0, 0, &first, &base, &count, &flag));
    command.IdxOffset = 1;
    command.ElemCount = UINT_MAX;
    assert(!xl_imgui_command_range(&data, 0, 0, &first, &base, &count, &flag));
    command.UserCallback = no_call;
    assert(xl_imgui_command_range(&data, 0, 0, &first, &base, &count, &flag) && flag);
    data.DisplaySize.x = 1073741824.0f;
    assert(!xl_imgui_pixel_size(&data, &l, &t));
    data.DisplaySize.x = 20;
    data.CmdLists.Size = 0;
    assert(!xl_imgui_pixel_size(&data, &l, &t));
    assert(xl_imgui_command_count(&data, 0) == -1);
    puts("ImGui draw list bounds and callback isolation ok");
}
