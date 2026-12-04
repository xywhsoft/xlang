#pragma once

#include "freetype_glyph_abi.h"
#include FT_CACHE_H
#include <stdbool.h>

typedef struct xl_ft_cache_manager xl_ft_cache_manager;
typedef struct xl_ft_cache_id xl_ft_cache_id;
typedef struct xl_ft_cache_node xl_ft_cache_node;
typedef struct xl_ft_cache_request xl_ft_cache_request;

typedef struct {
    xrtownershipref reference;
    bool (*Hold)(const void *);
    bool (*Drop)(const void *);
} xl_ft_cache_callback_owner;

typedef FT_Error (*xl_ft_cache_requester)(size_t, xl_ft_cache_request *, void *);

typedef struct {
    FT_Byte width, height;
    FT_Char left, top;
    FT_Byte format, max_grays;
    FT_Short pitch;
    FT_Char xadvance, yadvance;
    FT_Bool has_buffer;
} xl_ft_cached_bitmap_info;

FT_Error xl_ft_cache_open_memory(xl_ft_cache_request *, const uint8_t *, size_t, FT_Long);
FT_Error xl_ft_cache_new(FT_UInt, FT_UInt, FT_ULong, xl_ft_cache_requester, void *,
                         const xl_ft_cache_callback_owner *, xl_ft_cache_manager **);
FT_Error xl_ft_cache_new_on(void *, FT_UInt, FT_UInt, FT_ULong, xl_ft_cache_requester, void *,
                            const xl_ft_cache_callback_owner *, xl_ft_cache_manager **);
FT_Error xl_ft_cache_done(xl_ft_cache_manager *);
FT_Error xl_ft_cache_reset(xl_ft_cache_manager *);
FT_Error xl_ft_cache_id_new(xl_ft_cache_manager *, size_t, xl_ft_cache_id **);
void xl_ft_cache_id_done(xl_ft_cache_id *);
FT_Error xl_ft_cache_remove(xl_ft_cache_id *);
FT_Error xl_ft_cache_face(xl_ft_cache_id *, FT_Face *);
FT_Error xl_ft_cache_size(xl_ft_cache_id *, FT_UInt, FT_UInt, FT_Int, FT_UInt, FT_UInt,
                          const FT_Size_Metrics **);
FT_Error xl_ft_cache_cmap_new(xl_ft_cache_manager *, FTC_CMapCache *);
FT_Error xl_ft_cache_image_new(xl_ft_cache_manager *, FTC_ImageCache *);
FT_Error xl_ft_cache_bitmap_new(xl_ft_cache_manager *, FTC_SBitCache *);
FT_UInt xl_ft_cache_char(xl_ft_cache_id *, FTC_CMapCache, FT_Int, FT_UInt32);
FT_Error xl_ft_cache_image(xl_ft_cache_id *, FTC_ImageCache, FT_UInt, FT_UInt,
                           FT_Int32, FT_UInt, xl_ft_cache_node **);
FT_Error xl_ft_cache_image_scaler(xl_ft_cache_id *, FTC_ImageCache, FT_UInt, FT_UInt, FT_Int,
                                  FT_UInt, FT_UInt, FT_ULong, FT_UInt, xl_ft_cache_node **);
FT_Error xl_ft_cache_bitmap(xl_ft_cache_id *, FTC_SBitCache, FT_UInt, FT_UInt,
                            FT_Int32, FT_UInt, xl_ft_cache_node **);
FT_Error xl_ft_cache_bitmap_scaler(xl_ft_cache_id *, FTC_SBitCache, FT_UInt, FT_UInt, FT_Int,
                                   FT_UInt, FT_UInt, FT_ULong, FT_UInt, xl_ft_cache_node **);
void xl_ft_cache_node_done(xl_ft_cache_node *);
FT_Bool xl_ft_cache_node_live(const xl_ft_cache_node *);
FT_Glyph xl_ft_cache_node_glyph(const xl_ft_cache_node *);
FT_Error xl_ft_cache_node_glyph_copy(const xl_ft_cache_node *, void **);
int xl_ft_cache_node_bitmap(const xl_ft_cache_node *, xl_ft_cached_bitmap_info *);
FT_Error xl_ft_cache_node_pixels(const xl_ft_cache_node *, void **, size_t *);

static inline int xl_ft_cache_image_compare(xl_ft_cache_id *left, FT_UInt left_width,
                                             FT_UInt left_height, FT_Int32 left_flags,
                                             xl_ft_cache_id *right, FT_UInt right_width,
                                             FT_UInt right_height, FT_Int32 right_flags)
{
    const FTC_ImageTypeRec a = {left, left_width, left_height, left_flags};
    const FTC_ImageTypeRec b = {right, right_width, right_height, right_flags};
    return FTC_IMAGE_TYPE_COMPARE(&a, &b);
}
