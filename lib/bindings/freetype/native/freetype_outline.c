#include "../include/freetype_outline_abi.h"

#include <limits.h>
#include <string.h>

struct outline_visitor {
    xl_ft_outline_point_visit move;
    void *move_user;
    xl_ft_outline_point_visit line;
    void *line_user;
    xl_ft_outline_conic_visit conic;
    void *conic_user;
    xl_ft_outline_cubic_visit cubic;
    void *cubic_user;
};

static int move_to(const FT_Vector *to, void *user)
{
    struct outline_visitor *visitor = user;
    return visitor->move(to->x, to->y, visitor->move_user);
}

static int line_to(const FT_Vector *to, void *user)
{
    struct outline_visitor *visitor = user;
    return visitor->line(to->x, to->y, visitor->line_user);
}

static int conic_to(const FT_Vector *control, const FT_Vector *to, void *user)
{
    struct outline_visitor *visitor = user;
    return visitor->conic(control->x, control->y, to->x, to->y, visitor->conic_user);
}

static int cubic_to(const FT_Vector *first, const FT_Vector *second, const FT_Vector *to, void *user)
{
    struct outline_visitor *visitor = user;
    return visitor->cubic(first->x, first->y, second->x, second->y, to->x, to->y, visitor->cubic_user);
}

static int safe_coordinate(FT_Pos coordinate, FT_Pos scale, FT_Pos delta)
{
    FT_Pos product, adjusted;
    if (__builtin_mul_overflow(coordinate, scale, &product) ||
        __builtin_sub_overflow(product, delta, &adjusted)) return 0;
    // FreeType adds two scaled coordinates before dividing to form implicit midpoints.
    return adjusted >= LONG_MIN / 2 && adjusted <= LONG_MAX / 2;
}

static FT_Error check_scaling(const FT_Outline *outline, FT_Int shift, FT_Pos delta)
{
    if (shift < 0 || (unsigned int)shift >= sizeof(FT_Pos) * CHAR_BIT - 1) return FT_Err_Invalid_Argument;
    if (!outline->n_points) return FT_Err_Ok;
    FT_Pos scale = 1L << shift;
    FT_BBox bounds;
    FT_Outline_Get_CBox(outline, &bounds);
    if (!safe_coordinate(bounds.xMin, scale, delta) || !safe_coordinate(bounds.xMax, scale, delta) ||
        !safe_coordinate(bounds.yMin, scale, delta) || !safe_coordinate(bounds.yMax, scale, delta)) {
        return FT_Err_Invalid_Argument;
    }
    return FT_Err_Ok;
}

static int validate_move(const FT_Vector *to, void *user)
{
    (void)to;
    (void)user;
    return 0;
}

static int validate_conic(const FT_Vector *control, const FT_Vector *to, void *user)
{
    (void)control;
    return validate_move(to, user);
}

static int validate_cubic(const FT_Vector *first, const FT_Vector *second, const FT_Vector *to, void *user)
{
    (void)first;
    (void)second;
    return validate_move(to, user);
}

#ifdef _WIN32
#define API __declspec(dllexport)
#else
#define API __attribute__((visibility("default")))
#endif

API FT_Error xl_ft_outline_replace(FT_Glyph glyph, const FT_Vector *points, const uint8_t *tags, int point_count,
                                   const uint16_t *ends, int contour_count, FT_Int flags)
{
    FT_Outline *destination = xl_ft_outline(glyph);
    if (!destination) return FT_Err_Invalid_Glyph_Format;
    if (point_count < 0 || contour_count < 0 || contour_count > point_count ||
        (point_count && (!points || !tags)) || (contour_count && !ends) || (flags & FT_OUTLINE_OWNER)) {
        return FT_Err_Invalid_Argument;
    }
    if ((unsigned int)point_count > FT_OUTLINE_POINTS_MAX ||
        (unsigned int)contour_count > FT_OUTLINE_CONTOURS_MAX) return FT_Err_Array_Too_Large;
    for (int i = 0; i < point_count; ++i) {
        if (FT_CURVE_TAG(tags[i]) == 3) return FT_Err_Invalid_Outline;
    }

    FT_Outline replacement;
    FT_Error status = FT_Outline_New(glyph->library, (FT_UInt)point_count, contour_count, &replacement);
    if (status) return status;
    replacement.flags |= flags;
    if (point_count) {
        memcpy(replacement.points, points, (size_t)point_count * sizeof(*points));
        memcpy(replacement.tags, tags, (size_t)point_count * sizeof(*tags));
    }
    if (contour_count) memcpy(replacement.contours, ends, (size_t)contour_count * sizeof(*ends));

    status = FT_Outline_Check(&replacement);
    if (!status) status = check_scaling(&replacement, 0, 0);
    if (!status) {
        const FT_Outline_Funcs validator = {validate_move, validate_move, validate_conic, validate_cubic, 0, 0};
        status = FT_Outline_Decompose(&replacement, &validator, NULL);
    }
    if (status) {
        FT_Outline_Done(glyph->library, &replacement);
        return status;
    }
    status = FT_Outline_Done(glyph->library, destination);
    if (status) {
        FT_Outline_Done(glyph->library, &replacement);
        return status;
    }
    *destination = replacement;
    return FT_Err_Ok;
}

API FT_Error xl_ft_outline_decompose(FT_Outline *outline, FT_Int shift, FT_Pos delta,
                                     xl_ft_outline_point_visit move, void *move_user,
                                     xl_ft_outline_point_visit line, void *line_user,
                                     xl_ft_outline_conic_visit conic, void *conic_user,
                                     xl_ft_outline_cubic_visit cubic, void *cubic_user)
{
    if (!outline || !move || !line || !conic || !cubic) return FT_Err_Invalid_Argument;
    FT_Error status = check_scaling(outline, shift, delta);
    if (status) return status;
    const FT_Outline_Funcs emitters = {move_to, line_to, conic_to, cubic_to, shift, delta};
    struct outline_visitor visitor = {move, move_user, line, line_user, conic, conic_user, cubic, cubic_user};
    return FT_Outline_Decompose(outline, &emitters, &visitor);
}
