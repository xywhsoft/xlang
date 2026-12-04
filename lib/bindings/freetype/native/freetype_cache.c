#include "freetype_cache_owner.h"
#include "freetype_svg_hooks.h"

#include <limits.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define API __declspec(dllexport)
#else
#define API __attribute__((visibility("default")))
#endif

typedef struct FaceVersion FaceVersion;
struct FaceVersion {
    size_t key;
    size_t pins;
    bool retired;
    FaceVersion *next;
};

struct xl_ft_cache_manager {
    FTC_Manager native;
    void *library_owner;
    xl_ft_cache_requester requester;
    void *user;
    xl_ft_cache_callback_owner owner;
    size_t references;
    bool active;
    bool shared_library;
    FaceVersion *pending;
};

struct xl_ft_cache_id {
    xl_ft_cache_manager *manager;
    size_t key;
    FaceVersion *current;
};

struct xl_ft_cache_node {
    xl_ft_cache_manager *manager;
    FaceVersion *face;
    FTC_Node native;
    FT_Glyph glyph;
    FTC_SBit bitmap;
};

struct xl_ft_cache_request {
    FT_Library library;
    FT_Face face;
};

typedef struct {
    FT_StreamRec native;
    FT_Byte data[];
} MemoryStream;

static void close_memory_stream(FT_Stream stream)
{
    free(stream);
}

API FT_Error xl_ft_cache_open_memory(xl_ft_cache_request *request, const uint8_t *data, size_t length,
                                     FT_Long index)
{
    if (!request || request->face || !data || !length || length > LONG_MAX ||
        length > SIZE_MAX - sizeof(MemoryStream) || index < 0)
        return FT_Err_Invalid_Argument;
    MemoryStream *stream = malloc(sizeof(*stream) + length);
    if (!stream) return FT_Err_Out_Of_Memory;
    stream->native = (FT_StreamRec){.base = stream->data, .size = (FT_ULong)length,
                                    .close = close_memory_stream};
    memcpy(stream->data, data, length);
    FT_Open_Args args = {.flags = FT_OPEN_STREAM, .stream = &stream->native};
    return FT_Open_Face(request->library, &args, index, &request->face);
}

static FT_Error require_idle(const xl_ft_cache_manager *manager)
{
    if (!manager || !manager->native) return FT_Err_Invalid_Cache_Handle;
    if (manager->active || (manager->shared_library && xl_ft_svg_owner_busy(manager->library_owner)))
        return FT_Err_Invalid_Argument;
    return FT_Err_Ok;
}

static void release_manager(xl_ft_cache_manager *manager)
{
    if (--manager->references == 0) free(manager);
}

static void flush_face(xl_ft_cache_manager *manager, FaceVersion *version)
{
    if (manager->native) FTC_Manager_RemoveFaceID(manager->native, version);
    free(version);
}

static void retire_face(xl_ft_cache_manager *manager, FaceVersion *version)
{
    version->retired = true;
    if (version->pins) return;
    if (!manager->active) {
        flush_face(manager, version);
        return;
    }
    version->next = manager->pending;
    manager->pending = version;
}

static void end_lookup(xl_ft_cache_manager *manager)
{
    manager->active = false;
    while (manager->pending) {
        FaceVersion *version = manager->pending;
        manager->pending = version->next;
        flush_face(manager, version);
    }
}

static FT_Error begin_lookup(xl_ft_cache_id *id, FaceVersion **version)
{
    if (!id) return FT_Err_Invalid_Argument;
    FT_Error status = require_idle(id->manager);
    if (status) return status;
    if (!id->current) {
        id->current = calloc(1, sizeof(*id->current));
        if (!id->current) return FT_Err_Out_Of_Memory;
        id->current->key = id->key;
    }
    *version = id->current;
    id->manager->active = true;
    return FT_Err_Ok;
}

static FT_Error request_face(FTC_FaceID id, FT_Library library, FT_Pointer user, FT_Face *out)
{
    const FaceVersion *version = id;
    xl_ft_cache_manager *manager = user;
    xl_ft_cache_request request = {.library = library};
    *out = NULL;
    FT_Error status = manager->requester(version->key, &request, manager->user);
    if (status) {
        if (request.face) FT_Done_Face(request.face);
        return status;
    }
    if (!request.face) return FT_Err_Invalid_Face_Handle;
    *out = request.face;
    return FT_Err_Ok;
}

static FT_Error new_cache(void *shared, FT_UInt faces, FT_UInt sizes, FT_ULong bytes,
                           xl_ft_cache_requester requester, void *user,
                           const xl_ft_cache_callback_owner *owner, xl_ft_cache_manager **out)
{
    *out = NULL;
    if (!requester || !user || !owner || !owner->Hold || !owner->Drop)
        return FT_Err_Invalid_Argument;
    xl_ft_cache_manager *manager = calloc(1, sizeof(*manager));
    if (!manager) return FT_Err_Out_Of_Memory;
    FT_Library library;
    FT_Error status;
    if (shared) {
        status = xl_ft_share_library_owner(shared, &library);
        if (!status) manager->library_owner = shared;
    } else {
        status = xl_ft_new_library_owner(&manager->library_owner, &library);
    }
    if (!status)
        status = FTC_Manager_New(library, faces, sizes, bytes, request_face, manager, &manager->native);
    if (!status && !owner->Hold(user)) status = FT_Err_Out_Of_Memory;
    if (status) {
        if (manager->native) FTC_Manager_Done(manager->native);
        xl_ft_close(manager->library_owner);
        free(manager);
        return status;
    }
    manager->references = 1;
    manager->shared_library = shared != NULL;
    manager->requester = requester;
    manager->user = user;
    manager->owner = *owner;
    *out = manager;
    return FT_Err_Ok;
}

API FT_Error xl_ft_cache_new(FT_UInt faces, FT_UInt sizes, FT_ULong bytes,
                             xl_ft_cache_requester requester, void *user,
                             const xl_ft_cache_callback_owner *owner, xl_ft_cache_manager **out)
{
    return new_cache(NULL, faces, sizes, bytes, requester, user, owner, out);
}

API FT_Error xl_ft_cache_new_on(void *library, FT_UInt faces, FT_UInt sizes, FT_ULong bytes,
                                xl_ft_cache_requester requester, void *user,
                                const xl_ft_cache_callback_owner *owner, xl_ft_cache_manager **out)
{
    if (!library) {
        *out = NULL;
        return FT_Err_Invalid_Library_Handle;
    }
    return new_cache(library, faces, sizes, bytes, requester, user, owner, out);
}

API FT_Error xl_ft_cache_done(xl_ft_cache_manager *manager)
{
    if (!manager) return FT_Err_Ok;
    FT_Error status = require_idle(manager);
    if (status) return status;
    FTC_Manager native = manager->native;
    manager->native = NULL;
    FTC_Manager_Done(native);
    xl_ft_close(manager->library_owner);
    manager->library_owner = NULL;
    manager->owner.Drop(manager->user);
    release_manager(manager);
    return FT_Err_Ok;
}

API FT_Error xl_ft_cache_reset(xl_ft_cache_manager *manager)
{
    FT_Error status = require_idle(manager);
    if (!status) FTC_Manager_Reset(manager->native);
    return status;
}

API FT_Error xl_ft_cache_id_new(xl_ft_cache_manager *manager, size_t key, xl_ft_cache_id **out)
{
    *out = NULL;
    FT_Error status = require_idle(manager);
    if (status) return status;
    if (manager->references == SIZE_MAX) return FT_Err_Out_Of_Memory;
    xl_ft_cache_id *id = calloc(1, sizeof(*id));
    if (!id) return FT_Err_Out_Of_Memory;
    id->manager = manager;
    id->key = key;
    ++manager->references;
    *out = id;
    return FT_Err_Ok;
}

API void xl_ft_cache_id_done(xl_ft_cache_id *id)
{
    if (!id) return;
    xl_ft_cache_manager *manager = id->manager;
    if (id->current) retire_face(manager, id->current);
    free(id);
    release_manager(manager);
}

API FT_Error xl_ft_cache_remove(xl_ft_cache_id *id)
{
    if (!id) return FT_Err_Invalid_Argument;
    FT_Error status = require_idle(id->manager);
    if (!status && id->current) {
        FaceVersion *version = id->current;
        id->current = NULL;
        retire_face(id->manager, version);
    }
    return status;
}

API FT_Error xl_ft_cache_face(xl_ft_cache_id *id, FT_Face *out)
{
    *out = NULL;
    FaceVersion *version;
    FT_Error status = begin_lookup(id, &version);
    if (status) return status;
    xl_ft_cache_manager *manager = id->manager;
    status = FTC_Manager_LookupFace(manager->native, version, out);
    if (!status && version->retired) {
        *out = NULL;
        status = FT_Err_Invalid_Argument;
    }
    end_lookup(manager);
    return status;
}

API FT_Error xl_ft_cache_size(xl_ft_cache_id *id, FT_UInt width, FT_UInt height, FT_Int pixel,
                              FT_UInt x_res, FT_UInt y_res, const FT_Size_Metrics **out)
{
    *out = NULL;
    FaceVersion *version;
    FT_Error status = begin_lookup(id, &version);
    if (status) return status;
    xl_ft_cache_manager *manager = id->manager;
    FTC_ScalerRec scaler = {version, width, height, pixel, x_res, y_res};
    FT_Size size = NULL;
    status = FTC_Manager_LookupSize(manager->native, &scaler, &size);
    if (!status && version->retired) status = FT_Err_Invalid_Argument;
    if (!status) *out = &size->metrics;
    end_lookup(manager);
    return status;
}

API FT_Error xl_ft_cache_cmap_new(xl_ft_cache_manager *manager, FTC_CMapCache *out)
{
    *out = NULL;
    FT_Error status = require_idle(manager);
    return status ? status : FTC_CMapCache_New(manager->native, out);
}

API FT_Error xl_ft_cache_image_new(xl_ft_cache_manager *manager, FTC_ImageCache *out)
{
    *out = NULL;
    FT_Error status = require_idle(manager);
    return status ? status : FTC_ImageCache_New(manager->native, out);
}

API FT_Error xl_ft_cache_bitmap_new(xl_ft_cache_manager *manager, FTC_SBitCache *out)
{
    *out = NULL;
    FT_Error status = require_idle(manager);
    return status ? status : FTC_SBitCache_New(manager->native, out);
}

API FT_UInt xl_ft_cache_char(xl_ft_cache_id *id, FTC_CMapCache cache, FT_Int cmap, FT_UInt32 code)
{
    FaceVersion *version;
    if (!cache || begin_lookup(id, &version)) return 0;
    xl_ft_cache_manager *manager = id->manager;
    FT_UInt glyph = FTC_CMapCache_Lookup(cache, version, cmap, code);
    end_lookup(manager);
    return glyph;
}

static FT_Error begin_node(xl_ft_cache_id *id, xl_ft_cache_node **node, SvgFrame *frame)
{
    FaceVersion *version;
    FT_Error status = begin_lookup(id, &version);
    if (status) return status;
    xl_ft_cache_manager *manager = id->manager;
    /* FreeType stores a node's reference count in FT_Short. Keep room for
       the temporary lookup pin even if every handle addresses the same node. */
    if (manager->references == SIZE_MAX || version->pins >= SHRT_MAX - 1) {
        end_lookup(manager);
        return FT_Err_Out_Of_Memory;
    }
    *node = calloc(1, sizeof(**node));
    if (!*node) {
        end_lookup(manager);
        return FT_Err_Out_Of_Memory;
    }
    (*node)->manager = manager;
    (*node)->face = version;
    *frame = (SvgFrame){0};
    if (manager->shared_library) {
        status = xl_ft_svg_enter(manager->library_owner, frame);
        if (status) {
            free(*node);
            end_lookup(manager);
            return status;
        }
    }
    return FT_Err_Ok;
}

static FT_Error end_node(xl_ft_cache_id *id, xl_ft_cache_node *node, SvgFrame *frame,
                          FT_Error status, xl_ft_cache_node **out)
{
    xl_ft_cache_manager *manager = node->manager;
    if (manager->shared_library) status = xl_ft_svg_leave(frame, status);
    if (frame->failure && !node->face->retired) {
        id->current = NULL;
        retire_face(manager, node->face);
    }
    if (!status && node->face->retired) status = FT_Err_Invalid_Argument;
    if (status) {
        if (node->native) FTC_Node_Unref(node->native, manager->native);
        free(node);
    } else {
        ++manager->references;
        ++node->face->pins;
        *out = node;
    }
    end_lookup(manager);
    return status;
}

API FT_Error xl_ft_cache_image(xl_ft_cache_id *id, FTC_ImageCache cache, FT_UInt width,
                               FT_UInt height, FT_Int32 flags, FT_UInt glyph, xl_ft_cache_node **out)
{
    *out = NULL;
    if (!cache) return FT_Err_Invalid_Cache_Handle;
    xl_ft_cache_node *node;
    SvgFrame frame;
    FT_Error status = begin_node(id, &node, &frame);
    if (status) return status;
    FTC_ImageTypeRec type = {node->face, width, height, flags};
    status = FTC_ImageCache_Lookup(cache, &type, glyph, &node->glyph, &node->native);
    return end_node(id, node, &frame, status, out);
}

API FT_Error xl_ft_cache_image_scaler(xl_ft_cache_id *id, FTC_ImageCache cache, FT_UInt width,
                                      FT_UInt height, FT_Int pixel, FT_UInt x_res, FT_UInt y_res,
                                      FT_ULong flags, FT_UInt glyph, xl_ft_cache_node **out)
{
    *out = NULL;
    if (!cache) return FT_Err_Invalid_Cache_Handle;
    xl_ft_cache_node *node;
    SvgFrame frame;
    FT_Error status = begin_node(id, &node, &frame);
    if (status) return status;
    FTC_ScalerRec scaler = {node->face, width, height, pixel, x_res, y_res};
    status = FTC_ImageCache_LookupScaler(cache, &scaler, flags, glyph, &node->glyph, &node->native);
    return end_node(id, node, &frame, status, out);
}

API FT_Error xl_ft_cache_bitmap(xl_ft_cache_id *id, FTC_SBitCache cache, FT_UInt width,
                                FT_UInt height, FT_Int32 flags, FT_UInt glyph, xl_ft_cache_node **out)
{
    *out = NULL;
    if (!cache) return FT_Err_Invalid_Cache_Handle;
    xl_ft_cache_node *node;
    SvgFrame frame;
    FT_Error status = begin_node(id, &node, &frame);
    if (status) return status;
    FTC_ImageTypeRec type = {node->face, width, height, flags};
    status = FTC_SBitCache_Lookup(cache, &type, glyph, &node->bitmap, &node->native);
    return end_node(id, node, &frame, status, out);
}

API FT_Error xl_ft_cache_bitmap_scaler(xl_ft_cache_id *id, FTC_SBitCache cache, FT_UInt width,
                                       FT_UInt height, FT_Int pixel, FT_UInt x_res, FT_UInt y_res,
                                       FT_ULong flags, FT_UInt glyph, xl_ft_cache_node **out)
{
    *out = NULL;
    if (!cache) return FT_Err_Invalid_Cache_Handle;
    xl_ft_cache_node *node;
    SvgFrame frame;
    FT_Error status = begin_node(id, &node, &frame);
    if (status) return status;
    FTC_ScalerRec scaler = {node->face, width, height, pixel, x_res, y_res};
    status = FTC_SBitCache_LookupScaler(cache, &scaler, flags, glyph, &node->bitmap, &node->native);
    return end_node(id, node, &frame, status, out);
}

API void xl_ft_cache_node_done(xl_ft_cache_node *node)
{
    if (!node) return;
    xl_ft_cache_manager *manager = node->manager;
    if (manager->native) FTC_Node_Unref(node->native, manager->native);
    FaceVersion *version = node->face;
    if (--version->pins == 0 && version->retired) retire_face(manager, version);
    free(node);
    release_manager(manager);
}

API FT_Bool xl_ft_cache_node_live(const xl_ft_cache_node *node)
{
    return node && node->manager->native;
}

API FT_Glyph xl_ft_cache_node_glyph(const xl_ft_cache_node *node)
{
    return xl_ft_cache_node_live(node) ? node->glyph : NULL;
}

API FT_Error xl_ft_cache_node_glyph_copy(const xl_ft_cache_node *node, void **out)
{
    *out = NULL;
    FT_Glyph glyph = xl_ft_cache_node_glyph(node);
    if (!glyph) return FT_Err_Invalid_Cache_Handle;
    return xl_ft_copy_library_glyph(node->manager->library_owner, glyph, out);
}

API int xl_ft_cache_node_bitmap(const xl_ft_cache_node *node, xl_ft_cached_bitmap_info *out)
{
    if (!xl_ft_cache_node_live(node) || !node->bitmap) return false;
    const FTC_SBit b = node->bitmap;
    *out = (xl_ft_cached_bitmap_info){b->width, b->height, b->left, b->top, b->format,
                                      b->max_grays, b->pitch, b->xadvance, b->yadvance,
                                      b->buffer != NULL};
    return true;
}

API FT_Error xl_ft_cache_node_pixels(const xl_ft_cache_node *node, void **out, size_t *length)
{
    *out = NULL;
    *length = 0;
    if (!xl_ft_cache_node_live(node) || !node->bitmap) return FT_Err_Invalid_Cache_Handle;
    const FTC_SBit b = node->bitmap;
    size_t count = (size_t)abs(b->pitch) * b->height;
    if (!b->buffer || !count) return FT_Err_Ok;
    void *pixels = malloc(count);
    if (!pixels) return FT_Err_Out_Of_Memory;
    memcpy(pixels, b->buffer, count);
    *out = pixels;
    *length = count;
    return FT_Err_Ok;
}
