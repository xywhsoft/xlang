#include "freetype_variation_abi.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

_Static_assert(sizeof(xl_ft_master) == 13 * sizeof(unsigned long long), "Multiple Master record size");
_Static_assert(sizeof(FT_Fixed) == sizeof(long), "variation coordinate width");
_Static_assert(sizeof(FT_Fixed) == sizeof(FT_Long), "Multiple Master coordinate width");

typedef FT_Error (*NativeCoordinates)(FT_Face, FT_UInt, FT_Fixed *);
typedef FT_Error (*ReadCoordinates)(FT_Face, FT_UInt, void **);
typedef FT_Error (*SetCoordinates)(FT_Face, FT_Fixed *, size_t);

typedef struct {
    FT_Face direct;
    void *owner;
    FT_Face bridge;
} Faces;

static void same_name(xstrview view, const char *name)
{
    if (name) {
        assert(view.Data && (size_t)view.Size == strlen(name));
        assert(!memcmp(view.Data, name, (size_t)view.Size));
    } else {
        assert(!view.Data && !view.Size);
    }
}

static void compare_master(Faces faces)
{
    FT_Multi_Master direct = {0};
    xl_ft_master bridge = {0};
    FT_Error status = FT_Get_Multi_Master(faces.direct, &direct);
    assert(xl_ft_get_multi_master(faces.bridge, &bridge) == status);
    if (status) return;
    xl_ft_master_info counts = xl_ft_master_counts(&bridge);
    assert(counts.axes == direct.num_axis && counts.designs == direct.num_designs);
    for (FT_UInt i = 0; i < counts.axes; ++i) {
        xl_ft_master_axis found = xl_ft_master_axis_at(&bridge, i);
        assert(found.minimum == direct.axis[i].minimum && found.maximum == direct.axis[i].maximum);
        same_name(xl_ft_master_axis_name(&bridge, i), direct.axis[i].name);
    }
}

static void compare_variations(FT_Library library, Faces faces)
{
    FT_MM_Var *direct = NULL;
    void *bridge = NULL;
    FT_Error status = FT_Get_MM_Var(faces.direct, &direct);
    assert(xl_ft_get_mm_var(faces.owner, &bridge) == status);
    if (status) {
        assert(!direct && !bridge);
        return;
    }
    xl_ft_variation_info counts = xl_ft_var_counts(bridge);
    assert(counts.axes == direct->num_axis && counts.designs == direct->num_designs);
    assert(counts.instances == direct->num_namedstyles);
    for (FT_UInt index = 0; index < counts.axes; ++index) {
        const FT_Var_Axis *expected = &direct->axis[index];
        xl_ft_variation_axis axis = xl_ft_var_axis_at(bridge, index);
        assert(axis.minimum == expected->minimum && axis.default_value == expected->def);
        assert(axis.maximum == expected->maximum && axis.tag == expected->tag && axis.name_id == expected->strid);
        same_name(xl_ft_var_axis_name(bridge, index), expected->name);
        FT_UInt expected_flags = 0, flags = 0;
        assert(xl_ft_var_axis_flags(bridge, index, &flags) == FT_Get_Var_Axis_Flags(direct, index, &expected_flags));
        assert(flags == expected_flags);
    }
    FT_UInt bad_flags = 0, expected_bad_flags = 0;
    assert(xl_ft_var_axis_flags(bridge, counts.axes, &bad_flags) ==
           FT_Get_Var_Axis_Flags(direct, counts.axes, &expected_bad_flags));
    for (FT_UInt i = 0; i < counts.instances; ++i) {
        const FT_Var_Named_Style *expected = &direct->namedstyle[i];
        xl_ft_named_style instance = xl_ft_var_named_style(bridge, i);
        assert(instance.name_id == expected->strid && instance.postscript_name_id == expected->psid);
        for (FT_UInt axis = 0; axis < counts.axes; ++axis)
            assert(xl_ft_var_named_coordinate(bridge, i, axis) == expected->coords[axis]);
    }
    assert(FT_Done_MM_Var(library, direct) == 0);
    assert(xl_ft_done_mm_var(faces.owner, bridge) == 0);
}

static void compare_read(Faces faces, NativeCoordinates native, ReadCoordinates bridge, FT_UInt count)
{
    FT_Fixed expected[4] = {0};
    assert(count <= sizeof(expected) / sizeof(expected[0]));
    FT_Error status = native(faces.direct, count, expected);
    void *values = NULL;
    assert(bridge(faces.bridge, count, &values) == status);
    if (status || !count) {
        assert(!values);
    } else {
        for (FT_UInt i = 0; i < count; ++i)
            assert(xl_ft_variation_coordinate(values, i) == expected[i]);
    }
    xl_ft_free(values);
}

static void compare_coords(Faces faces)
{
    compare_read(faces, FT_Get_Var_Design_Coordinates, xl_ft_get_var_design, 0);
    compare_read(faces, FT_Get_Var_Design_Coordinates, xl_ft_get_var_design, 3);
    compare_read(faces, FT_Get_MM_Blend_Coordinates, xl_ft_get_mm_blend, 3);
    compare_read(faces, FT_Get_Var_Blend_Coordinates, xl_ft_get_var_blend, 3);
    assert((faces.direct->face_flags & ~FT_FACE_FLAG_EXTERNAL_STREAM) ==
           (faces.bridge->face_flags & ~FT_FACE_FLAG_EXTERNAL_STREAM));
    assert(faces.direct->face_index == faces.bridge->face_index);
}

static void set_coordinates(Faces faces, NativeCoordinates direct, SetCoordinates bridge,
                            FT_Fixed *coords, FT_UInt count, FT_Error expected)
{
    assert(direct(faces.direct, count, coords) == expected);
    assert(bridge(faces.bridge, coords, count) == expected);
    compare_coords(faces);
}

static void compare_weight_vectors(Faces faces)
{
    for (FT_UInt capacity = 0; capacity <= 4; ++capacity) {
        FT_Fixed expected[4] = {0};
        FT_UInt required = capacity, count = 0;
        void *values = NULL;
        FT_Error status = FT_Get_MM_WeightVector(faces.direct, &required, expected);
        assert(xl_ft_get_mm_weights(faces.bridge, capacity, &count, &values) == status);
        assert(required == count);
        if (status || !capacity) assert(!values);
        else {
            for (FT_UInt i = 0; i < capacity; ++i)
                assert(xl_ft_variation_coordinate(values, i) == expected[i]);
        }
        xl_ft_free(values);
    }
}

static void compare_settings(Faces faces, int adobe)
{
    FT_UInt default_native = 0, default_bridge = 0;
    assert(FT_Get_Default_Named_Instance(faces.direct, &default_native) == 0);
    assert(FT_Get_Default_Named_Instance(faces.bridge, &default_bridge) == 0);
    assert(default_native == default_bridge);
    compare_coords(faces);
    compare_weight_vectors(faces);

    FT_Fixed design[3] = {520 * 65536L, 120 * 65536L, 770 * 65536L};
    FT_Fixed blend[3] = {32768, 16384, 32768};
    if (adobe) {
        FT_Fixed mm_design[2] = {500, 100};
        set_coordinates(faces, FT_Set_MM_Design_Coordinates, xl_ft_set_mm_design, mm_design, 2, FT_Err_Ok);
        set_coordinates(faces, FT_Set_MM_WeightVector, xl_ft_set_mm_weights, blend, 1, FT_Err_Ok);
        compare_weight_vectors(faces);
        set_coordinates(faces, FT_Set_MM_WeightVector, xl_ft_set_mm_weights, blend, 3, FT_Err_Ok);
        compare_weight_vectors(faces);
        set_coordinates(faces, FT_Set_MM_WeightVector, xl_ft_set_mm_weights, NULL, 0, FT_Err_Ok);
        compare_weight_vectors(faces);
    } else {
        set_coordinates(faces, FT_Set_MM_Design_Coordinates, xl_ft_set_mm_design, design, 2, FT_Err_Invalid_Argument);
        set_coordinates(faces, FT_Set_MM_WeightVector, xl_ft_set_mm_weights, blend, 2, FT_Err_Invalid_Argument);
        assert(FT_Set_Named_Instance(faces.direct, 1) == 0);
        assert(FT_Set_Named_Instance(faces.bridge, 1) == 0);
        compare_coords(faces);
    }
    set_coordinates(faces, FT_Set_Var_Design_Coordinates, xl_ft_set_var_design, design, 1, FT_Err_Ok);
    set_coordinates(faces, FT_Set_Var_Design_Coordinates, xl_ft_set_var_design, NULL, 0, FT_Err_Ok);
    set_coordinates(faces, FT_Set_Var_Blend_Coordinates, xl_ft_set_var_blend, blend, 3, FT_Err_Ok);
    set_coordinates(faces, FT_Set_MM_Blend_Coordinates, xl_ft_set_mm_blend, NULL, 0, FT_Err_Ok);
    assert(FT_Set_Named_Instance(faces.direct, default_native) == 0);
    assert(FT_Set_Named_Instance(faces.bridge, default_bridge) == 0);
    assert(FT_Set_Named_Instance(faces.direct, 99) == FT_Set_Named_Instance(faces.bridge, 99));
    compare_coords(faces);
}

int main(int argc, char **argv)
{
    assert(argc == 4);
    FT_Library library;
    assert(FT_Init_FreeType(&library) == 0);
    for (int i = 1; i < argc; ++i) {
        Faces faces = {0};
        assert(FT_New_Face(library, argv[i], 0, &faces.direct) == 0);
        faces.owner = xl_ft_open(argv[i], 0);
        assert(xl_ft_error(faces.owner) == 0);
        faces.bridge = xl_ft_face(faces.owner);
        compare_master(faces);
        compare_variations(library, faces);
        if (i < 3) compare_settings(faces, i == 2);
        void *retained = NULL;
        if (i < 3) assert(xl_ft_get_mm_var(faces.owner, &retained) == 0);
        xl_ft_close(faces.owner);
        if (retained) {
            assert(xl_ft_var_counts(retained).axes > 0);
            assert(xl_ft_done_mm_var(faces.owner, retained) == 0);
        }
        FT_Done_Face(faces.direct);
    }
    assert(FT_Done_FreeType(library) == 0);
    puts("FreeType native variation parity ok");
    return 0;
}
