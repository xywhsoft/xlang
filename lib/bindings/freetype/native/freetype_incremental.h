#pragma once

#include FT_INCREMENTAL_H

// A composite glyph can have several outstanding data requests. Each
// successful request owns its bytes independently of the language runtime.
typedef struct GlyphBlock {
    struct GlyphBlock *next;
    FT_UInt index, length;
    FT_Byte bytes[];
} GlyphBlock;

enum { REQUEST_DATA = 1, RELEASE_DATA, REQUEST_METRICS };

struct IncrementalSource {
    FT_Incremental_InterfaceRec interface_record;
    FT_Incremental_FuncsRec funcs;
    Font *library;
    xl_ft_incremental_callback callback;
    xl_ft_reader_owner owner;
    void *user;
    GlyphBlock *blocks;
    FT_Error error;
    FT_Bool started;
};

struct xl_ft_incremental_request {
    int event;
    FT_UInt index;
    GlyphBlock *block;
    FT_Bool vertical;
    FT_Incremental_MetricsRec *input;
    FT_Incremental_MetricsRec output;
    int changed;
};

static FT_Error remember_glyph_error(IncrementalSource *source, FT_Error error)
{
    if (error && !source->error) source->error = error;
    return error;
}

static FT_Error incremental_notify(IncrementalSource *source, xl_ft_incremental_request *request)
{
    if (source->library->in_reader)
        return remember_glyph_error(source, FT_Err_Invalid_Argument);
    source->library->in_reader = 1;
    FT_Error error = source->callback(request, source->user);
    source->library->in_reader = 0;
    return remember_glyph_error(source, error);
}

static FT_Error incremental_get(FT_Incremental handle, FT_UInt index, FT_Data *data)
{
    IncrementalSource *source = (IncrementalSource *)handle;
    xl_ft_incremental_request request = {.event = REQUEST_DATA, .index = index};
    *data = (FT_Data){0};
    FT_Error error = incremental_notify(source, &request);
    if (error) {
        free(request.block);
        return error;
    }
    if (!request.block) return remember_glyph_error(source, FT_Err_Invalid_Argument);
    request.block->next = source->blocks;
    source->blocks = request.block;
    data->pointer = request.block->bytes;
    data->length = request.block->length;
    return FT_Err_Ok;
}

static void release_block(IncrementalSource *source, GlyphBlock **slot)
{
    GlyphBlock *block = *slot;
    *slot = block->next;
    xl_ft_incremental_request request = {.event = RELEASE_DATA, .index = block->index, .block = block};
    // FreeType's free_glyph_data returns void. Remember any callback error
    // for the caller without skipping the actual release.
    incremental_notify(source, &request);
    free(block);
}

static void incremental_free(FT_Incremental handle, FT_Data *data)
{
    IncrementalSource *source = (IncrementalSource *)handle;
    GlyphBlock **slot = &source->blocks;
    while (*slot && (*slot)->bytes != data->pointer) slot = &(*slot)->next;
    if (*slot) release_block(source, slot);
    *data = (FT_Data){0};
}

static FT_Error incremental_metrics(FT_Incremental handle, FT_UInt index, FT_Bool vertical,
                                     FT_Incremental_MetricsRec *metrics)
{
    xl_ft_incremental_request request = {.event = REQUEST_METRICS, .index = index,
                                          .vertical = vertical, .input = metrics};
    FT_Error error = incremental_notify((IncrementalSource *)handle, &request);
    if (!error && request.changed) *metrics = request.output;
    return error;
}

static void release_incremental(IncrementalSource *source)
{
    while (source->blocks) release_block(source, &source->blocks);
    source->owner.Drop(source->user);
    free(source);
}

API FT_Error xl_ft_incremental_take_error(void *handle)
{
    Font *font = handle;
    if (!font || !font->incremental) return FT_Err_Ok;
    FT_Error error = font->incremental->error;
    font->incremental->error = FT_Err_Ok;
    return error;
}

API int xl_ft_incremental_event(const xl_ft_incremental_request *request) { return request->event; }
API FT_UInt xl_ft_incremental_index(const xl_ft_incremental_request *request) { return request->index; }
API FT_UInt xl_ft_incremental_length(const xl_ft_incremental_request *request)
{
    return request->block ? request->block->length : 0;
}

API FT_Error xl_ft_incremental_supply(xl_ft_incremental_request *request,
    const uint8_t *data, size_t size, size_t offset, size_t count)
{
    if (!request || request->event != REQUEST_DATA || request->block ||
        offset > size || count > size - offset || (count && !data) ||
        count > UINT_MAX || count > SIZE_MAX - sizeof(GlyphBlock)) return FT_Err_Invalid_Argument;
    GlyphBlock *block = malloc(sizeof(*block) + (count ? count : 1));
    if (!block) return FT_Err_Out_Of_Memory;
    block->index = request->index;
    block->length = (FT_UInt)count;
    if (count) memcpy(block->bytes, data + offset, count);
    request->block = block;
    return FT_Err_Ok;
}

API int xl_ft_incremental_vertical(const xl_ft_incremental_request *request)
{
    return request->vertical != 0;
}

API FT_Long xl_ft_incremental_metric(const xl_ft_incremental_request *request, int field)
{
    if (!request->input) return 0;
    const FT_Incremental_MetricsRec *m = request->changed ? &request->output : request->input;
    switch (field) {
    case 0: return m->bearing_x;
    case 1: return m->bearing_y;
    case 2: return m->advance;
    case 3: return m->advance_v;
    default: return 0;
    }
}

API FT_Error xl_ft_incremental_update(xl_ft_incremental_request *request,
    FT_Long x, FT_Long y, FT_Long advance, FT_Long advance_v)
{
    if (!request || request->event != REQUEST_METRICS) return FT_Err_Invalid_Argument;
    request->output = (FT_Incremental_MetricsRec){x, y, advance, advance_v};
    request->changed = 1;
    return FT_Err_Ok;
}
