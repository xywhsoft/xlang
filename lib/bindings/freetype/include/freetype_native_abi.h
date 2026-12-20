#pragma once

#include "freetype_binding_abi.h"
#include FT_MODULE_H
#include FT_DRIVER_H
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

typedef struct xl_ft_darkening_curve {
    FT_Int values[8];
} xl_ft_darkening_curve;

static inline const char *xl_ft_driver_name(int driver)
{
    switch (driver) {
    case 0: return "autofitter";
    case 1: return "cff";
    case 2: return "type1";
    case 3: return "t1cid";
    default: return NULL;
    }
}

static inline FT_Error xl_ft_driver_darkening(FT_Library library, int driver, FT_Int *disabled)
{
    const char *module = xl_ft_driver_name(driver);
    FT_Bool flag = 0;
    FT_Error status = module ? FT_Property_Get(library, module, "no-stem-darkening", &flag)
                             : FT_Err_Invalid_Argument;
    *disabled = !status && flag;
    return status;
}

static inline FT_Error xl_ft_driver_set_darkening(FT_Library library, int driver, FT_Int disabled)
{
    const char *module = xl_ft_driver_name(driver);
    FT_Bool flag = disabled != 0;
    return module ? FT_Property_Set(library, module, "no-stem-darkening", &flag) : FT_Err_Invalid_Argument;
}

static inline FT_Error xl_ft_autofit_darkening(FT_Library library, FT_Int *disabled)
{
    return xl_ft_driver_darkening(library, 0, disabled);
}

static inline FT_Error xl_ft_autofit_set_darkening(FT_Library library, FT_Int disabled)
{
    return xl_ft_driver_set_darkening(library, 0, disabled);
}

static inline FT_Error xl_ft_get_curve(FT_Library library, int driver, xl_ft_darkening_curve *out)
{
    const char *module = xl_ft_driver_name(driver);
    xl_ft_darkening_curve curve = {{0}};
    FT_Error status = module ? FT_Property_Get(library, module, "darkening-parameters", curve.values)
                             : FT_Err_Invalid_Argument;
    if (status) {
        for (int i = 0; i < 8; ++i) curve.values[i] = 0;
    }
    *out = curve;
    return status;
}

static inline FT_Error xl_ft_set_curve(FT_Library library, int driver, xl_ft_darkening_curve curve)
{
    const char *module = xl_ft_driver_name(driver);
    return module ? FT_Property_Set(library, module, "darkening-parameters", curve.values)
                  : FT_Err_Invalid_Argument;
}

static inline FT_Error xl_ft_get_hint_engine(FT_Library library, int driver, FT_UInt *out)
{
    const char *module = xl_ft_driver_name(driver);
    FT_UInt value = 0;
    FT_Error status = module ? FT_Property_Get(library, module, "hinting-engine", &value)
                             : FT_Err_Invalid_Argument;
    *out = status ? 0 : value;
    return status;
}

static inline FT_Error xl_ft_set_hint_engine(FT_Library library, int driver, FT_UInt value)
{
    const char *module = xl_ft_driver_name(driver);
    return module ? FT_Property_Set(library, module, "hinting-engine", &value) : FT_Err_Invalid_Argument;
}

static inline FT_Error xl_ft_driver_seed(FT_Library library, int driver, FT_Int32 seed)
{
    const char *module = xl_ft_driver_name(driver);
    return module ? FT_Property_Set(library, module, "random-seed", &seed) : FT_Err_Invalid_Argument;
}

static inline FT_Error xl_ft_autofit_x_height(FT_Face face, FT_UInt *limit)
{
    FT_Prop_IncreaseXHeight property = { face, 0 };
    *limit = 0;
    if (!face || !face->glyph) return FT_Err_Invalid_Face_Handle;
    FT_Error status = FT_Property_Get(face->glyph->library, "autofitter", "increase-x-height", &property);
    if (!status) *limit = property.limit;
    return status;
}

static inline FT_Error xl_ft_autofit_set_x_height(FT_Face face, FT_UInt limit)
{
    FT_Prop_IncreaseXHeight property = { face, limit };
    if (!face || !face->glyph) return FT_Err_Invalid_Face_Handle;
    return FT_Property_Set(face->glyph->library, "autofitter", "increase-x-height", &property);
}

// Never return the borrowed map across the ABI. Copy only values already
// present in this face, since the style index and flags are build-specific.
static inline FT_Error xl_ft_autofit_entry(FT_Face face, FT_UInt source, FT_UInt target,
                                           FT_Int copy, FT_UInt *entry)
{
    FT_Prop_GlyphToScriptMap property = { face, NULL };
    *entry = 0;
    if (!face || !face->glyph) return FT_Err_Invalid_Face_Handle;
    if (face->num_glyphs <= 0 || source >= (FT_ULong)face->num_glyphs ||
        (copy && target >= (FT_ULong)face->num_glyphs))
        return FT_Err_Invalid_Glyph_Index;
    FT_Error status = FT_Property_Get(face->glyph->library, "autofitter", "glyph-to-script-map", &property);
    if (status) return status;
    if (!property.map) return FT_Err_Invalid_Table;
    *entry = property.map[source];
    if (copy) property.map[target] = property.map[source];
    return 0;
}

/* The sdf and bsdf modules use FT_Int storage for these four properties.
 * Keep the property names and output sizes inside this typed boundary. */
static inline const char *xl_ft_sdf_property(int field)
{
    switch (field) {
        case 0: return "spread";
        case 1: return "flip_sign";
        case 2: return "flip_y";
        case 3: return "overlaps";
        default: return NULL;
    }
}

static inline FT_Error xl_ft_sdf_get(FT_Library library, int bitmap, int field, int *value)
{
    const char *name = xl_ft_sdf_property(field);
    FT_Int setting = 0;
    if (!value) return FT_Err_Invalid_Argument;
    *value = 0;
    if (!name) return FT_Err_Invalid_Argument;
    FT_Error error = FT_Property_Get(library, bitmap ? "bsdf" : "sdf", name, &setting);
    if (!error) *value = setting;
    return error;
}

static inline FT_Error xl_ft_sdf_set(FT_Library library, int bitmap, int field, int value)
{
    const char *name = xl_ft_sdf_property(field);
    if (!name || (field && value != 0 && value != 1)) return FT_Err_Invalid_Argument;
    FT_Int setting = value;
    return FT_Property_Set(library, bitmap ? "bsdf" : "sdf", name, &setting);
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
