#include "../include/freetype_computations_abi.h"

#include <assert.h>
#include <stdio.h>

_Static_assert(FT_ANGLE_PI == 11796480, "angle units");
_Static_assert(FT_ANGLE_2PI == 23592960, "full circle");
_Static_assert(FT_ANGLE_PI2 == 5898240, "quarter circle");
_Static_assert(FT_ANGLE_PI4 == 2949120, "eighth circle");

static void print_vector(FT_Vector vector)
{
    printf("%ld\n%ld\n", vector.x, vector.y);
}

static void print_matrix(FT_Matrix matrix)
{
    printf("%ld\n%ld\n%ld\n%ld\n", matrix.xx, matrix.xy, matrix.yx, matrix.yy);
}

static void equal_vector(FT_Vector a, FT_Vector b)
{
    assert(a.x == b.x && a.y == b.y);
}

static void equal_matrix(FT_Matrix a, FT_Matrix b)
{
    assert(a.xx == b.xx && a.xy == b.xy && a.yx == b.yx && a.yy == b.yy);
}

static void check_matrices(void)
{
    FT_Matrix shear = {65536, 65536, 0, 65536};
    FT_Matrix scale = {131072, 0, 0, 196608};
    FT_Matrix expected = scale;
    FT_Matrix_Multiply(&shear, &expected);
    FT_Matrix product = xl_ft_matrix_multiply(&shear, scale);
    equal_matrix(product, expected);
    print_matrix(expected);

    const FT_Matrix inputs[] = { shear, {65536, 65536, 65536, 65536} };
    for (size_t i = 0; i < sizeof(inputs)/sizeof(*inputs); ++i) {
        expected = inputs[i];
        FT_Error status = FT_Matrix_Invert(&expected);
        FT_Matrix actual;
        assert(xl_ft_matrix_invert(inputs[i], &actual) == status);
        equal_matrix(actual, expected);
        printf("%d\n", status);
        print_matrix(expected);
    }

    FT_Vector vector = {2, -3};
    FT_Vector target = vector;
    FT_Vector_Transform(&target, &shear);
    equal_vector(xl_ft_vector_transform(vector, &shear), target);
    print_vector(target);
}

static void check_angles(void)
{
    printf("%ld\n%ld\n%ld\n%ld\n%ld\n%ld\n",
           FT_Sin(FT_ANGLE_PI2), FT_Cos(FT_ANGLE_PI), FT_Tan(FT_ANGLE_PI4),
           FT_Atan2(0, 65536), FT_Angle_Diff(350L * 65536, 10L * 65536),
           FT_Angle_Diff(FT_ANGLE_PI, 0));
    FT_Vector unit;
    FT_Vector_Unit(&unit, FT_ANGLE_PI2);
    equal_vector(xl_ft_vector_unit(FT_ANGLE_PI2), unit);
    print_vector(unit);

    FT_Vector vector = {3 * 65536L, 4 * 65536L};
    FT_Vector rotated = vector;
    FT_Vector_Rotate(&rotated, FT_ANGLE_PI2);
    equal_vector(xl_ft_vector_rotate(vector, FT_ANGLE_PI2), rotated);
    print_vector(rotated);
    FT_Fixed length = 0;
    FT_Angle angle = 0;
    FT_Vector_Polarize(&vector, &length, &angle);
    FT_Fixed adapted_length = 0;
    FT_Angle adapted_angle = 0;
    xl_ft_vector_polarize(vector, &adapted_length, &adapted_angle);
    assert(adapted_length == length && adapted_angle == angle);
    assert(xl_ft_vector_length(vector) == FT_Vector_Length(&vector));
    printf("%ld\n%ld\n%ld\n", FT_Vector_Length(&vector), length, angle);
    FT_Vector rebuilt;
    FT_Vector_From_Polar(&rebuilt, length, angle);
    equal_vector(xl_ft_vector_from_polar(length, angle), rebuilt);
    print_vector(rebuilt);

    FT_Vector zero = {0};
    length = angle = 0;
    FT_Vector_Polarize(&zero, &length, &angle);
    printf("%ld\n%ld\n", length, angle);
}

int main(void)
{
    printf("%ld\n%ld\n%ld\n%ld\n%ld\n%ld\n%ld\n%ld\n",
           FT_MulDiv(19, -13, 7), FT_MulDiv(-1, 1, 0), FT_MulFix(-3, 32768),
           FT_DivFix(3, 2), FT_DivFix(-1, 0), FT_RoundFix(-98304),
           FT_CeilFix(-98304), FT_FloorFix(-98304));
    check_matrices();
    check_angles();
    puts("FreeType computations API ok");
}
