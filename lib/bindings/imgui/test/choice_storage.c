#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include <stddef.h>
#include <string.h>
#include <dcimgui.h>

/* Force allocation and callback failures without changing ImGui's allocator. */
static int allocations, releases, fail_at, calls;
static ImGuiContext *active, *owner, *other;
static void *label_alloc(size_t n) {
    return ++allocations == fail_at ? NULL : malloc(n);
}
static void label_free(void *ptr) {
    ++releases;
    free(ptr);
}

static void request_items(const char *label, int *current, const char *(*get)(void *, int),
                          void *user, int count, int height) {
    assert(!strcmp(label, "choose") && *current == 1 && count == 4 && height == 3);
    assert(!get(user, -1) && !get(user, count) && calls == 0);
    const char *value = get(user, 0);
    assert(value && !strcmp(value, "short"));
    for (int index = 1; index < count; ++index) {
        value = get(user, index);
        assert(active == owner);
        if (fail_at && index >= fail_at) {
            assert(!value && calls == fail_at + 1);
        } else {
            assert(value && strlen(value) == (size_t)index * 200);
            assert(value[0] == 'a' + index && value[strlen(value) - 1] == value[0]);
        }
    }
}

#define ImGui_GetCurrentContext() (active)
#define ImGui_SetCurrentContext(ctx) ((void)(active = (ctx)))
#define ImGui_ListBoxCallbackEx request_items
#define ImGui_ComboCallbackEx request_items
#define malloc label_alloc
#define free label_free
#include "../include/imgui_widgets.h"
#undef malloc
#undef free

static int provide(void *user, void *request) {
    int index = xl_imgui_item_index(request);
    assert(index == calls++ && user == &calls);
    active = other;
    if (!index) {
        assert(!xl_imgui_item_text(request, "a\0b", 3));
        return xl_imgui_item_text(request, "short", 5);
    }
    char text[600];
    memset(text, 'a' + index, sizeof(text));
    int ok = xl_imgui_item_text(request, text, (size_t)index * 200);
    memset(text, 'x', sizeof(text));
    return ok;
}

static void check_drops(void) {
    ImGuiPayload payload = {0};
    void *copy = NULL;
    size_t size = 0;
    unsigned source = 0;
    payload.SourceId = 42;
    assert(xl_imgui_copy_drop(&payload, &copy, &size, &source) == 1 && !copy && !size && source == 42);
    char bytes[] = "A\0B";
    payload.DataSize = 3;
    assert(xl_imgui_copy_drop(&payload, &copy, &size, &source) < 0);
    payload.Data = bytes;
    payload.Preview = true;
    fail_at = 1;
    assert(xl_imgui_copy_drop(&payload, &copy, &size, &source) < 0 && !copy);
    payload.Delivery = true;
    assert(xl_imgui_copy_drop(&payload, &copy, &size, &source) == 7);
    bytes[0] = 'Z';
    assert(size == 3 && !memcmp(copy, "A\0B", 3));
    xl_imgui_drop_free(copy);
    assert(allocations == 2 && releases == 1);
}

int main(void) {
    check_drops();
    static max_align_t contexts[2];
    owner = active = (ImGuiContext *)&contexts[0];
    other = (ImGuiContext *)&contexts[1];
    for (int list = 0; list <= 1; ++list) {
        for (fail_at = 0; fail_at <= 3; ++fail_at) {
            allocations = releases = calls = 0;
            assert(xl_imgui_choice("choose", 1, 4, 3, list != 0, provide, &calls) == 1);
            assert(active == owner && allocations == (fail_at ? fail_at : 3));
            assert(releases == (fail_at ? fail_at - 1 : 3));
        }
    }
    puts("ImGui choice allocation and cleanup ok");
    return 0;
}
