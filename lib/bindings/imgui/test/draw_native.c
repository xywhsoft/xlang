#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

static int fail_alloc;
static void *test_alloc(size_t length)
{
    return fail_alloc ? NULL : malloc(length);
}

#define malloc test_alloc
#include "../include/imgui_widgets.h"
#undef malloc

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
    data.CmdListsCount = data.CmdLists.Size = data.CmdLists.Capacity = 1;
    data.CmdLists.Data = lists;
    list.CmdBuffer.Size = list.CmdBuffer.Capacity = 1;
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
    ImDrawVert vertex[50] = {0};
    ImDrawIdx index[9] = {65535, 65535, 65535, 0, 1, 2, 0, 2, 3};
    vertex[46].pos.x = 1.5f;
    vertex[46].uv.y = 0.25f;
    vertex[46].col = 0xff123456;
    list.CmdBuffer.Capacity = 0;
    assert(xl_imgui_command_count(&data, 0) == -1 && !xl_imgui_mesh_valid(&data, 0));
    list.CmdBuffer.Capacity = 1;
    list.VtxBuffer.Size = list.VtxBuffer.Capacity = 50;
    list.IdxBuffer.Capacity = 9;
    assert(!xl_imgui_mesh_valid(&data, 0));
    list.VtxBuffer.Data = vertex;
    list.IdxBuffer.Data = index;
    assert(xl_imgui_mesh_valid(&data, 0));
    index[8] = 4;
    assert(!xl_imgui_mesh_valid(&data, 0));
    index[8] = 3;
    list.IdxBuffer.Capacity = 8;
    assert(!xl_imgui_mesh_valid(&data, 0));
    void *copy = &data;
    size_t size = 1;
    assert(!xl_imgui_mesh_copy(&data, 0, 1, &copy, &size) && !copy && !size);
    list.IdxBuffer.Capacity = 9;
    fail_alloc = 1;
    assert(xl_imgui_mesh_copy(&data, 0, 0, &copy, &size) == -1 && !copy && !size);
    fail_alloc = 0;
    assert(xl_imgui_mesh_copy(&data, 0, 0, &copy, &size) == 1 && size == sizeof(vertex));
    vertex[46].col = 0;
    float x, y, u, v;
    unsigned color;
    char unaligned[sizeof(vertex) + 1];
    memcpy(unaligned + 1, copy, size);
    free(copy);
    assert(xl_imgui_mesh_vertex(unaligned + 1, size, 46, &x, &y, &u, &v, &color));
    assert(x == 1.5f && v == 0.25f && color == 0xff123456);
    assert(!xl_imgui_mesh_vertex(unaligned + 1, size, (size_t)-1, &x, &y, &u, &v, &color));
    assert(!xl_imgui_mesh_vertex(unaligned + 1, size - 1, 0, &x, &y, &u, &v, &color));
    assert(xl_imgui_mesh_copy(&data, 0, 1, &copy, &size) == 1 && size == sizeof(index));
    index[8] = 0;
    assert(xl_imgui_mesh_index(copy, size, 8) == 3 && xl_imgui_mesh_index(copy, size, 9) < 0);
    assert(xl_imgui_mesh_index(copy, size - 1, 0) < 0);
    free(copy);
    list.IdxBuffer.Size = 0;
    assert(xl_imgui_mesh_copy(&data, 0, 1, &copy, &size) == 1 && !copy && !size);
    list.IdxBuffer.Size = 9;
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
    assert(xl_imgui_mesh_valid(&data, 0));
    assert(xl_imgui_command_range(&data, 0, 0, &first, &base, &count, &flag) && flag);
    data.DisplaySize.x = 1073741824.0f;
    assert(!xl_imgui_pixel_size(&data, &l, &t));
    data.DisplaySize.x = 20;
    data.CmdLists.Size = 0;
    assert(!xl_imgui_pixel_size(&data, &l, &t));
    assert(xl_imgui_command_count(&data, 0) == -1);
    puts("ImGui draw bounds, copied mesh and callback isolation ok");
}
