#include "freetype_svg_hooks.h"
#include "../include/freetype_library_abi.h"
#include FT_MODULE_H

#include <limits.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define API __declspec(dllexport)
#else
#define API __attribute__((visibility("default")))
#endif

enum { INIT, DONE, PRESET, RENDER, CALLBACK_COUNT };

typedef struct {
    void *user;
    xl_ft_svg_callback_owner owner;
} Callback;

typedef struct {
    xl_ft_svg_init_hook initialize;
    xl_ft_svg_done_hook done;
    xl_ft_svg_preset_hook preset;
    xl_ft_svg_render_hook render;
    Callback refs[CALLBACK_COUNT];
} Callbacks;

struct SvgHooks {
    Callbacks callbacks;
    FT_Library library;
    bool active;
    bool initialized;
};

struct xl_ft_svg_slot {
    FT_GlyphSlot native;
    bool rendering;
    bool configured;
};

static _Thread_local SvgFrame *current_frame;

static SvgHooks *owner_hooks(void *owner)
{
    SvgHooks **record = xl_ft_svg_hooks_storage(owner);
    return record ? *record : NULL;
}

API FT_Bool xl_ft_svg_owner_busy(void *owner)
{
    const SvgHooks *hooks = owner_hooks(owner);
    return xl_ft_reader_busy(owner) || (hooks && hooks->active);
}

FT_Error xl_ft_svg_enter(void *owner, SvgFrame *frame)
{
    SvgHooks *hooks = owner_hooks(owner);
    *frame = (SvgFrame){.hooks = hooks};
    if (hooks) {
        if (hooks->active) return FT_Err_Invalid_Argument;
        hooks->active = true;
        frame->previous = current_frame;
        current_frame = frame;
    }
    return FT_Err_Ok;
}

FT_Error xl_ft_svg_leave(SvgFrame *frame, FT_Error status)
{
    if (frame->hooks) {
        current_frame = frame->previous;
        frame->hooks->active = false;
    }
    return frame->failure ? frame->failure : status;
}

static void call_done(SvgHooks *hooks)
{
    if (hooks->initialized) {
        hooks->initialized = false;
        hooks->callbacks.done(hooks->callbacks.refs[DONE].user);
    }
}

static void drop_callbacks(const Callbacks *callbacks, size_t held)
{
    while (held) {
        const Callback *entry = &callbacks->refs[--held];
        entry->owner.Drop(entry->user);
    }
}

void xl_ft_svg_hooks_destroy(SvgHooks *hooks)
{
    if (!hooks) return;
    hooks->active = true;
    call_done(hooks);
    if (hooks->callbacks.initialize) drop_callbacks(&hooks->callbacks, CALLBACK_COUNT);
    free(hooks);
}

static FT_Error svg_init(FT_Pointer *state)
{
    *state = NULL;
    return FT_Err_Ok;
}

static void svg_done(FT_Pointer *state)
{
    SvgHooks *hooks = *state;
    if (hooks) {
        hooks->active = true;
        call_done(hooks);
        hooks->active = false;
        *state = NULL;
    }
}

static FT_Error record_failure(SvgFrame *frame, FT_Error error)
{
    if (!frame->failure) frame->failure = error;
    return error;
}

static FT_Error svg_preset(FT_GlyphSlot slot, FT_Bool cache, FT_Pointer *state)
{
    SvgFrame *frame = current_frame;
    if (!frame || !frame->hooks) return FT_Err_Missing_SVG_Hooks;
    SvgHooks *hooks = frame->hooks;
    Callbacks *callbacks = &hooks->callbacks;
    /* The init callback has no slot or userdata. Bind the native state
       when preset receives the first slot for this library. */
    FT_Error status = frame->failure;
    if (!status && (slot->library != hooks->library || !callbacks->initialize))
        status = FT_Err_Missing_SVG_Hooks;
    if (!status) *state = hooks;
    if (!status && !hooks->initialized) {
        status = callbacks->initialize(callbacks->refs[INIT].user);
        hooks->initialized = !status;
    }
    if (!status) {
        xl_ft_svg_slot view = {.native = slot};
        status = callbacks->preset(&view, cache, callbacks->refs[PRESET].user);
        if (!status && !view.configured) status = FT_Err_Invalid_Argument;
    }
    if (status) {
        /* The native renderer can discard the preset status and allocate
           immediately. Clear the pending layout before returning an error. */
        slot->bitmap.rows = 0;
        slot->bitmap.width = 0;
        slot->bitmap.pitch = 0;
    }
    return record_failure(frame, status);
}

static FT_Error svg_render(FT_GlyphSlot slot, FT_Pointer *state)
{
    SvgFrame *frame = current_frame;
    if (!frame || !frame->hooks) return FT_Err_Missing_SVG_Hooks;
    if (frame->failure) return frame->failure;
    SvgHooks *hooks = *state;
    if (hooks != frame->hooks || !hooks->callbacks.render)
        return record_failure(frame, FT_Err_Missing_SVG_Hooks);
    xl_ft_svg_slot view = {.native = slot, .rendering = true};
    FT_Error status = hooks->callbacks.render(&view, hooks->callbacks.refs[RENDER].user);
    if (!status && !view.configured) status = FT_Err_Invalid_Argument;
#if FREETYPE_MAJOR == 2 && FREETYPE_MINOR < 15
    if (!status && !slot->face) frame->detached_bitmap = slot->bitmap;
#endif
    return record_failure(frame, status);
}

API FT_Error xl_ft_svg_set_hooks(void *library, xl_ft_svg_init_hook initialize, void *init_user,
    const xl_ft_svg_callback_owner *init_owner, xl_ft_svg_done_hook done, void *done_user,
    const xl_ft_svg_callback_owner *done_owner, xl_ft_svg_preset_hook preset, void *preset_user,
    const xl_ft_svg_callback_owner *preset_owner, xl_ft_svg_render_hook render, void *render_user,
    const xl_ft_svg_callback_owner *render_owner)
{
    SvgHooks **storage = xl_ft_svg_hooks_storage(library);
    FT_Library native = xl_ft_library_native(library);
    if (!native || !storage) return FT_Err_Invalid_Library_Handle;
    SvgHooks *hooks = *storage;
    if ((hooks && hooks->active) || !initialize || !done || !preset || !render)
        return FT_Err_Invalid_Argument;

    const xl_ft_svg_callback_owner *owners[CALLBACK_COUNT] = {init_owner, done_owner, preset_owner, render_owner};
    void *users[CALLBACK_COUNT] = {init_user, done_user, preset_user, render_user};
    Callbacks next = {.initialize = initialize, .done = done, .preset = preset, .render = render};
    size_t held = 0;
    FT_Error status = FT_Err_Ok;
    for (; held < CALLBACK_COUNT; ++held) {
        const xl_ft_svg_callback_owner *owner = owners[held];
        if (!owner || !owner->Hold || !owner->Drop || !users[held]) {
            status = FT_Err_Invalid_Argument;
            break;
        }
        if (!owner->Hold(users[held])) {
            status = FT_Err_Out_Of_Memory;
            break;
        }
        next.refs[held] = (Callback){.user = users[held], .owner = *owner};
    }
    if (!status && !hooks) {
        hooks = calloc(1, sizeof(*hooks));
        if (!hooks) status = FT_Err_Out_Of_Memory;
        else {
            SVG_RendererHooks api = {svg_init, svg_done, svg_render, svg_preset};
            hooks->library = native;
            status = FT_Property_Set(native, "ot-svg", "svg-hooks", &api);
            if (status) free(hooks);
            else *storage = hooks;
        }
    }
    if (status) {
        drop_callbacks(&next, held);
        return status;
    }
    hooks->active = true;
    call_done(hooks);
    if (hooks->callbacks.initialize) drop_callbacks(&hooks->callbacks, CALLBACK_COUNT);
    hooks->callbacks = next;
    hooks->active = false;
    return FT_Err_Ok;
}

API FT_Error xl_ft_svg_clear_hooks(void *library)
{
    if (!xl_ft_library_native(library)) return FT_Err_Invalid_Library_Handle;
    SvgHooks *hooks = owner_hooks(library);
    if (!hooks || !hooks->callbacks.initialize) return FT_Err_Ok;
    if (hooks->active) return FT_Err_Invalid_Argument;
    hooks->active = true;
    call_done(hooks);
    drop_callbacks(&hooks->callbacks, CALLBACK_COUNT);
    hooks->callbacks = (Callbacks){0};
    hooks->active = false;
    return FT_Err_Ok;
}

API FT_Error xl_ft_svg_callback_document(xl_ft_svg_slot *slot, xl_ft_svg_info *info, void **bytes, size_t *size)
{
    return xl_ft_svg_slot_document(slot->native, info, bytes, size);
}

API void xl_ft_svg_callback_metrics(xl_ft_svg_slot *slot, FT_Glyph_Metrics *metrics)
{
    *metrics = slot->native->metrics;
}

API FT_Error xl_ft_svg_callback_set_metrics(xl_ft_svg_slot *slot, const FT_Glyph_Metrics *metrics)
{
    if (slot->rendering) return FT_Err_Invalid_Argument;
    slot->native->metrics = *metrics;
    return FT_Err_Ok;
}

API void xl_ft_svg_callback_bitmap(xl_ft_svg_slot *slot, xl_ft_svg_bitmap_info *info)
{
    FT_GlyphSlot native = slot->native;
    const FT_Bitmap *bitmap = &native->bitmap;
    *info = (xl_ft_svg_bitmap_info){bitmap->width, bitmap->rows, bitmap->pitch,
                                   native->bitmap_left, native->bitmap_top,
                                   bitmap->pixel_mode, bitmap->num_grays};
}

API FT_Error xl_ft_svg_callback_preset(xl_ft_svg_slot *slot, FT_UInt width, FT_UInt rows, FT_Int pitch,
                                      FT_Byte mode, FT_Int left, FT_Int top)
{
    static const unsigned pixel_bits[FT_PIXEL_MODE_MAX] = {
        [FT_PIXEL_MODE_MONO] = 1, [FT_PIXEL_MODE_GRAY] = 8,
        [FT_PIXEL_MODE_GRAY2] = 2, [FT_PIXEL_MODE_GRAY4] = 4,
        [FT_PIXEL_MODE_LCD] = 8, [FT_PIXEL_MODE_LCD_V] = 8, [FT_PIXEL_MODE_BGRA] = 32
    };
    if (slot->rendering || mode >= FT_PIXEL_MODE_MAX || !pixel_bits[mode] || pitch < 0)
        return FT_Err_Invalid_Argument;
    uint64_t row_bytes = ((uint64_t)width * pixel_bits[mode] + 7) / 8;
    if (row_bytes > (FT_UInt)pitch || (pitch && rows > (FT_UInt)(INT_MAX / pitch)))
        return FT_Err_Invalid_Argument;
    FT_GlyphSlot native = slot->native;
    native->bitmap.width = width;
    native->bitmap.rows = rows;
    native->bitmap.pitch = pitch;
    native->bitmap.pixel_mode = mode;
    native->bitmap_left = left;
    native->bitmap_top = top;
    slot->configured = true;
    return FT_Err_Ok;
}

API FT_Error xl_ft_svg_callback_pixels(xl_ft_svg_slot *slot, const uint8_t *data, size_t length, size_t offset)
{
    const FT_Bitmap *bitmap = &slot->native->bitmap;
    if (!slot->rendering || bitmap->pitch < 0) return FT_Err_Invalid_Argument;
    size_t size = (size_t)bitmap->pitch * bitmap->rows;
    if (offset > size || length > size - offset || (length && (!bitmap->buffer || !data)))
        return FT_Err_Invalid_Argument;
    if (length) memcpy(bitmap->buffer + offset, data, length);
    return FT_Err_Ok;
}

API FT_Error xl_ft_svg_callback_finish(xl_ft_svg_slot *slot, FT_UShort grays)
{
    if (!slot->rendering) return FT_Err_Invalid_Argument;
    slot->native->bitmap.num_grays = grays;
    slot->native->format = FT_GLYPH_FORMAT_BITMAP;
    slot->configured = true;
    return FT_Err_Ok;
}
