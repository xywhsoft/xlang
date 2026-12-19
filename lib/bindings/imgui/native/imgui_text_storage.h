#ifndef XL_IMGUI_TEXT_STORAGE_H
#define XL_IMGUI_TEXT_STORAGE_H

#include <dcimgui.h>
#include <climits>
#include <cstdlib>
#include <cstring>

struct TextStorage {
    char *value;
    int capacity;
};

static inline TextStorage *text_storage_new(const char *value,
                                            void *(*allocate)(size_t) = std::malloc)
{
    if (!value) return nullptr;
    size_t len = std::strlen(value);
    if (len >= INT_MAX) return nullptr;
    auto storage = static_cast<TextStorage *>(allocate(sizeof(TextStorage)));
    if (!storage) return nullptr;
    storage->capacity = static_cast<int>(len) + 1;
    storage->value = static_cast<char *>(allocate(storage->capacity));
    if (!storage->value) {
        std::free(storage);
        return nullptr;
    }
    std::memcpy(storage->value, value, len + 1);
    return storage;
}

static inline void text_storage_free(TextStorage *storage)
{
    if (!storage) return;
    std::free(storage->value);
    std::free(storage);
}

static inline bool text_storage_resize(TextStorage *storage, ImGuiInputTextCallbackData *event,
                                       void *(*grow)(void *, size_t) = std::realloc)
{
    if (event->BufSize > storage->capacity) {
        char *grown = static_cast<char *>(grow(storage->value, event->BufSize));
        if (!grown) {
            // ImGui still copies back after a denied resize. Leave one valid
            // byte for its terminator and discard this private buffer later.
            event->Buf = storage->value;
            event->BufSize = 1;
            event->BufTextLen = 0;
            return false;
        }
        storage->value = grown;
        storage->capacity = event->BufSize;
    }
    event->Buf = storage->value;
    event->BufSize = storage->capacity;
    return true;
}
#endif
