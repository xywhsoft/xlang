#pragma once

#include "freetype_binding_abi.h"
#include FT_MODULE_H
#include FT_RENDER_H
#include FT_BITMAP_H
#include FT_PARAMETER_TAGS_H
#include <freetype/ftlogging.h>

// Raw handles in this interface are separate from managed Face and Library
// owners. The public FreeType typedefs remain on the C side of the ABI.
FT_Error xl_ft_raw_new_library(void *memory, void **out);

static inline FT_Error xl_ft_raw_reference_library(void *library)
{
    return FT_Reference_Library((FT_Library)library);
}

static inline FT_Error xl_ft_raw_done_library(void *library)
{
    return FT_Done_Library((FT_Library)library);
}

static inline void xl_ft_raw_add_defaults(void *library)
{
    FT_Add_Default_Modules((FT_Library)library);
}

static inline void xl_ft_raw_set_defaults(void *library)
{
    FT_Set_Default_Properties((FT_Library)library);
}

static inline FT_Error xl_ft_raw_add_module(void *library, void *clazz)
{
    return FT_Add_Module((FT_Library)library, (const FT_Module_Class *)clazz);
}

static inline void *xl_ft_raw_get_module(void *library, const char *name)
{
    return FT_Get_Module((FT_Library)library, name);
}

static inline FT_Error xl_ft_raw_remove_module(void *library, void *module)
{
    return FT_Remove_Module((FT_Library)library, (FT_Module)module);
}

static inline void *xl_ft_raw_get_renderer(void *library, FT_UInt format)
{
    return FT_Get_Renderer((FT_Library)library, (FT_Glyph_Format)format);
}

static inline FT_Error xl_ft_raw_set_renderer(void *library, void *renderer,
                                              FT_UInt count, void *params)
{
    return FT_Set_Renderer((FT_Library)library, (FT_Renderer)renderer, count, (FT_Parameter *)params);
}

static inline FT_Error xl_ft_raw_property_get(void *library, const char *module,
                                             const char *name, void *value)
{
    return FT_Property_Get((FT_Library)library, module, name, value);
}

static inline FT_Error xl_ft_raw_property_set(void *library, const char *module,
                                             const char *name, void *value)
{
    return FT_Property_Set((FT_Library)library, module, name, value);
}

static inline FT_Error xl_ft_raw_new_face(void *library, const char *path, FT_Long index, void **out)
{
    FT_Face face = NULL;
    FT_Error status = FT_New_Face((FT_Library)library, path, index, &face);
    *out = status ? NULL : face;
    return status;
}

static inline FT_Error xl_ft_raw_attach_file(void *face, const char *path)
{
    return FT_Attach_File((FT_Face)face, path);
}

static inline FT_Error xl_ft_raw_reference_face(void *face)
{
    return FT_Reference_Face((FT_Face)face);
}

static inline FT_Error xl_ft_raw_done_face(void *face)
{
    return FT_Done_Face((FT_Face)face);
}

static inline FT_Error xl_ft_raw_face_properties(void *face, FT_UInt count, void *params)
{
    return FT_Face_Properties((FT_Face)face, count, (FT_Parameter *)params);
}

static inline FT_Error xl_ft_set_random_seed(FT_Face face, FT_Int32 value, FT_Int reset)
{
    FT_Parameter property = {FT_PARAM_TAG_RANDOM_SEED, reset ? NULL : &value};
    return FT_Face_Properties(face, 1, &property);
}

static inline FT_Error xl_ft_set_darkening(FT_Face face, FT_Int disabled, FT_Int reset)
{
    FT_Bool no_darkening = (FT_Bool)disabled;
    FT_Parameter property = {FT_PARAM_TAG_STEM_DARKENING, reset ? NULL : &no_darkening};
    return FT_Face_Properties(face, 1, &property);
}

static inline FT_Error xl_ft_interpreter_version(FT_Library library, FT_UInt *value)
{
    return FT_Property_Get(library, "truetype", "interpreter-version", value);
}

static inline FT_Error xl_ft_set_interpreter_version(FT_Library library, FT_UInt value)
{
    return FT_Property_Set(library, "truetype", "interpreter-version", &value);
}

static inline void xl_ft_raw_bitmap_new(void *bitmap)
{
    FT_Bitmap_New((FT_Bitmap *)bitmap);
}

static inline void xl_ft_raw_debug_hook(void *library, FT_UInt index, void *hook)
{
    FT_Set_Debug_Hook((FT_Library)library, index, (FT_DebugHook_Func)hook);
}

static inline void xl_ft_raw_trace_level(void *level)
{
    FT_Trace_Set_Level((const char *)level);
}

static inline void xl_ft_raw_log_handler(void *callback)
{
    FT_Set_Log_Handler((FT_Custom_Log_Handler)callback);
}
