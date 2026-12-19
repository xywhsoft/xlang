// Compile with the pinned Dear Bindings dcimgui.h on the include path.
#include "../native/imgui_text_storage.h"
#include <cassert>
#include <cstdio>

static int fail_at;

static void *allocate(size_t n)
{
    return --fail_at == 0 ? nullptr : std::malloc(n);
}

static void *deny(void *, size_t)
{
    return nullptr;
}

int main()
{
    for (int i = 1; i <= 2; ++i) {
        fail_at = i;
        assert(!text_storage_new("seed", allocate));
    }
    text_storage_free(nullptr);
    TextStorage *storage = text_storage_new("seed");
    assert(storage && storage->capacity == 5);
    ImGuiInputTextCallbackData event = {};
    event.Buf = storage->value;
    event.BufSize = 4096;
    event.BufTextLen = 4095;
    char *original = event.Buf;
    assert(!text_storage_resize(storage, &event, deny));
    assert(storage->value == original && storage->capacity == 5);
    assert(event.Buf == original && event.BufSize == 1 && !event.BufTextLen);
    assert(!std::strcmp(original, "seed"));
    event.Buf[0] = 0;
    text_storage_free(storage);

    storage = text_storage_new("");
    event.BufSize = 4096;
    event.BufTextLen = 4095;
    assert(text_storage_resize(storage, &event));
    assert(event.Buf == storage->value && event.BufSize == 4096);
    std::memset(event.Buf, 'x', event.BufTextLen);
    event.Buf[event.BufTextLen] = 0;
    event.BufSize = 2;
    event.BufTextLen = 1;
    assert(text_storage_resize(storage, &event, deny));
    assert(event.Buf == storage->value && event.BufSize == 4096);
    text_storage_free(storage);
    std::puts("ImGui edit allocation and retry ok");
}
