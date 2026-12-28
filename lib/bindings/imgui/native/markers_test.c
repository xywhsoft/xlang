/* Link directly to the staged bridge. The CPU visitor must skip all foreign
 * callbacks and leave their native user data untouched. */
#include <assert.h>
#include <stdio.h>
#include "../include/imgui_widgets.h"

extern ImGuiContext *xl_imgui_create(void);
extern int xl_imgui_frame(ImGuiContext *, float, float, float);
extern int xl_imgui_begin(ImGuiContext *, const char *);
extern void xl_imgui_end(ImGuiContext *);
extern ImDrawData *xl_imgui_render(ImGuiContext *);
extern void xl_imgui_destroy(ImGuiContext *);

static void unrelated(const ImDrawList *list, const ImDrawCmd *cmd)
{
    (void)list;
    (void)cmd;
    assert(0 && "CPU traversal must skip raw renderer callbacks");
}

struct Visit {
    ImGuiContext *context;
    int count;
    int limit;
};

static int inspect(void *opaque, int id)
{
    struct Visit *v = opaque;
    assert(ImGui_GetCurrentContext() == v->context);
    assert(id == 101 + v->count);
    ++v->count;
    ImGui_SetCurrentContext(NULL);
    return v->count != v->limit;
}

int main(void)
{
    ImGuiContext *context = xl_imgui_create();
    assert(context);
    for (int round = 0; round < 32; ++round) {
        assert(xl_imgui_frame(context, 420, 300, 1.0f / 60.0f));
        assert(xl_imgui_begin(context, "Markers"));
        ImDrawList *list = ImGui_GetWindowDrawList();
        assert(!xl_imgui_add_marker(0));
        for (int i = 0; i < 32; ++i) {
            unsigned char pad[3] = {0xa5, 0x32, (unsigned char)i};
            ImDrawList_AddCallbackEx(list, unrelated, pad, sizeof(pad));
            assert(xl_imgui_add_marker(101 + i));
        }
        xl_imgui_end(context);
        ImDrawData *frame = xl_imgui_render(context);
        assert(frame && frame->Valid);
        int index = -1;
        for (int i = 0; i < frame->CmdListsCount; ++i)
            if (frame->CmdLists.Data[i] == list) index = i;
        assert(index >= 0 && xl_imgui_marker_id(frame, index, -1) == -1);
        assert(xl_imgui_marker_id(frame, frame->CmdListsCount, 0) == -1);
        int raw = 0, markers = 0;
        for (int i = 0; i < list->CmdBuffer.Size; ++i) {
            ImDrawCmd *cmd = &list->CmdBuffer.Data[i];
            int id = xl_imgui_marker_id(frame, index, i);
            if (cmd->UserCallback == unrelated) {
                const unsigned char *p = cmd->UserCallbackData;
                assert(id == 0 && p && p[0] == 0xa5 && p[1] == 0x32 && p[2] == raw);
                ++raw;
            } else if (cmd->UserCallback) {
                assert(id == 101 + markers);
                ++markers;
                ImDrawCmd saved = *cmd;
                cmd->UserCallbackDataOffset = INT_MAX;
                assert(xl_imgui_marker_id(frame, index, i) == -1);
                *cmd = saved;
                cmd->UserCallbackData = NULL;
                assert(xl_imgui_marker_id(frame, index, i) == -1);
                *cmd = saved;
                cmd->UserCallbackDataSize = 1;
                assert(xl_imgui_marker_id(frame, index, i) == -1);
                *cmd = saved;
                cmd->UserCallback(list, cmd); /* no visitor retained */
            } else {
                assert(id == 0);
            }
        }
        assert(raw == 32 && markers == 32);
        struct Visit visit = {context, 0, round + 1};
        assert(xl_imgui_visit_markers(context, 0, 0, 0, 0, inspect, &visit) == -1);
        assert(visit.count == round + 1 && ImGui_GetCurrentContext() == context);
        visit.count = visit.limit = 0;
        assert(xl_imgui_visit_markers(context, 0, 0, 0, 0, inspect, &visit) == 32);
        assert(visit.count == 32 && ImGui_GetCurrentContext() == context);
    }
    xl_imgui_destroy(context);
    puts("ImGui marker payloads, foreign callbacks and stop positions ok");
    return 0;
}
