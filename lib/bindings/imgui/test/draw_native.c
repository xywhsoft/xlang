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

static void test_textures(ImDrawData *data, ImDrawCmd *command)
{
    unsigned long long id = 0;
    int slot, w, h, channels;
    void *copy;
    size_t length;
    command->TexRef._TexID = 0xf123456789abcdefULL;
    assert(xl_imgui_command_texture(data, 0, 0, &slot, &id));
    assert(slot == -1 && id == command->TexRef._TexID);

    ImTextureData source = {0};
    ImTextureData unregistered = {0};
    ImTextureData *entries[] = {NULL, &source};
    ImVector_ImTextureDataPtr table = {2, 2, entries};
    unsigned char pixels[] = {0, 255, 120, 30, 12, 2, 1, 254};
    source.TexID = 0xff123456789abcdeULL;
    source.Pixels = pixels;
    source.Width = 2;
    source.Height = 1;
    source.Format = ImTextureFormat_RGBA32;
    source.BytesPerPixel = 4;
    source.Status = ImTextureStatus_WantCreate;
    command->TexRef._TexData = &source;
    data->Textures = &table;
    assert(!xl_imgui_command_texture(data, 0, 0, &slot, &id));
    command->TexRef._TexID = ImTextureID_Invalid;
    assert(xl_imgui_command_texture(data, 0, 0, &slot, &id) && slot == 1 && id == source.TexID);
    command->TexRef._TexData = &unregistered;
    assert(!xl_imgui_command_texture(data, 0, 0, &slot, &id) && slot == -1 && !id);
    command->TexRef._TexData = &source;
    command->UserCallback = no_call;
    assert(!xl_imgui_command_texture(data, 0, 0, &slot, &id));
    command->UserCallback = NULL;
    table.Capacity = 1;
    assert(!xl_imgui_command_texture(data, 0, 0, &slot, &id));
    table.Capacity = 2;
    assert(!xl_imgui_copy_texture(data, 0, 8, &copy, &length, &w, &h, &channels));
    assert(!xl_imgui_copy_texture(data, 2, 8, &copy, &length, &w, &h, &channels));
    assert(xl_imgui_copy_texture(data, 1, 7, &copy, &length, &w, &h, &channels) == -2);
    assert(!copy && !length && !w && !h && !channels);
    fail_alloc = 1;
    assert(xl_imgui_copy_texture(data, 1, 8, &copy, &length, &w, &h, &channels) == -1);
    assert(!copy && !length && !w && !h && !channels);
    fail_alloc = 0;
    assert(xl_imgui_copy_texture(data, 1, 8, &copy, &length, &w, &h, &channels) == 1);
    assert(length == sizeof(pixels) && w == 2 && h == 1 && channels == 4);
    assert(!memcmp(copy, pixels, length));
    pixels[2] = 0;
    assert(((unsigned char *)copy)[2] == 120);
    free(copy);
    source.Width = INT_MAX;
    assert(!xl_imgui_copy_texture(data, 1, 8, &copy, &length, &w, &h, &channels));
    source.Width = 2;
    source.Height = 4;
    source.Format = ImTextureFormat_Alpha8;
    assert(!xl_imgui_copy_texture(data, 1, 8, &copy, &length, &w, &h, &channels));
    source.BytesPerPixel = 1;
    source.Status = ImTextureStatus_WantUpdates;
    assert(xl_imgui_copy_texture(data, 1, 8, &copy, &length, &w, &h, &channels) == 1);
    assert(length == 8 && w == 2 && h == 4 && channels == 1 && !memcmp(copy, pixels, length));
    free(copy);
    source.Status = ImTextureStatus_Destroyed;
    assert(!xl_imgui_copy_texture(data, 1, 8, &copy, &length, &w, &h, &channels));
    source.Status = ImTextureStatus_OK;
    source.Pixels = NULL;
    assert(!xl_imgui_copy_texture(data, 1, 8, &copy, &length, &w, &h, &channels));
    data->Textures = NULL;
    command->TexRef._TexData = NULL;
}

static void test_canvas(void)
{
    /* Cycle the starting vertex, reverse the winding and reflect the input.
     * The normalized polygon must keep its first point and have positive area. */
    const ImVec2 convex[] = {{0, 0}, {16, 0}, {19, 4}, {12, 12}, {1, 6}};
    const ImVec2 concave[] = {{0, 0}, {16, 0}, {16, 4}, {4, 4}, {4, 12}, {0, 12}};
    const ImVec2 crossing[] = {{0, 0}, {16, 0}, {0, 4}, {16, 12}, {0, 12}, {12, 5}};
    const ImVec2 touching[] = {{0, 0}, {16, 0}, {16, 12}, {4, 0}, {0, 12}};
    const ImVec2 *shapes[] = {convex, concave, crossing, touching};
    const int sizes[] = {5, 6, 6, 5}, expected[] = {1, 2, 0, 0};
    for (int kind = 0; kind < 4; ++kind) {
        int n = sizes[kind];
        for (int start = 0; start < n; ++start)
            for (int step = -1; step <= 1; step += 2)
                for (int sign = -1; sign <= 1; sign += 2) {
                    ImVec2 p[6];
                    for (int i = 0; i < n; ++i) {
                        ImVec2 a = shapes[kind][(n + start + step * i) % n];
                        p[i] = (ImVec2){-40.5f + a.x * sign, 100.25f + a.y};
                    }
                    ImVec2 first = p[0];
                    assert(xl_imgui_polygon(p, n) == expected[kind]);
                    if (!expected[kind]) continue;
                    assert(first.x == p[0].x && first.y == p[0].y);
                    double twice = 0;
                    for (int i = 0; i < n; ++i) {
                        ImVec2 a = p[i], b = p[(i + 1) % n];
                        twice += a.x * b.y - a.y * b.x;
                    }
                    assert(twice > 0);
                }
    }
    ImVec2 short_edge[] = {{0, 1}, {0, 1}, {0, 0}};
    assert(!xl_imgui_polygon(short_edge, 3));
    assert(!xl_imgui_polygon(short_edge, 513));
    assert(!xl_imgui_polygon(NULL, 3));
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

    test_canvas();
    test_textures(&data, &command);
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
