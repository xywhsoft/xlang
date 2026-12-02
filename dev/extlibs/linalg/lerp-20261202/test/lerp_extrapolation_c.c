/* 直接覆盖公开 C ABI；有限预期值均由可精确表示的二次幂推得。 */
#define XRT_MODULE_MATH
#define XRT_MODULE_VALUE_CONTAINER
#include "xrt.h"
#include "../include/linalg_native.h"
#include <float.h>
#include <math.h>
#include <stdio.h>

static unsigned cases, failures;

static void check_tolerance(double a, double b, double t, double expected, double tolerance)
{
    double result = xlin_lerp(a, b, t);
    bool match = isnan(expected) ? isnan(result) : result == expected;
    if (!match && tolerance > 0.0 && isfinite(result)) match = fabs(result - expected) <= tolerance;
    ++cases;
    if (xrtGetError() || !match ||
        (expected == 0.0 && !!signbit(result) != !!signbit(expected))) {
        if (failures < 8) fprintf(stderr, "case %u: %.17g != %.17g\n", cases, result, expected);
        ++failures;
    }
}

static void check(double a, double b, double t, double expected)
{
    check_tolerance(a, b, t, expected, 0.0);
}

int main(void)
{
    /* 正负端点、两侧外推、两种端点顺序和真正溢出对照。 */
    for (int exp = 1015; exp <= 1023; ++exp) for (int sign = -1; sign <= 1; sign += 2) {
        double a = ldexp((double)sign, exp), b = a * 0.5;
        for (int t = 2; t <= 32; ++t) {
            double expected = ldexp((double)(sign * (2 - t)), exp - 1);
            check(a, b, (double)t, expected);
            check(b, a, (double)(1 - t), expected);
        }
        check(a, b, 0.0, a);
        check(a, b, 1.0, b);
        check(a, b, 0.5, a * 0.75);
        check(a, -a, 0.5, 0.0);
    }
    double a = DBL_MAX, b = a * 0.5;
    /* 半幅乘加不是融合运算；在 DBL_MAX / 2 处允许一 ULP，但必须有限。 */
    const double ulp = 0x1p970;
    check_tolerance(a, b, 3.0, -b, ulp);
    check_tolerance(b, a, -2.0, -b, ulp);
    check_tolerance(-a, -b, 3.0, b, ulp);
    check(a, b, 4.0, -a);
    check(a, b, 5.0, -INFINITY);
    check(a, a, DBL_MAX, a);
    check(-0.0, 0.0, 0.0, -0.0);
    check(0.0, -0.0, 1.0, -0.0);
    check(-0.0, -0.0, 2.0, 0.0);
    check(1.0, 2.0, INFINITY, INFINITY);
    check(INFINITY, 1.0, 2.0, NAN);
    check(1.0, 2.0, NAN, NAN);
    check(NAN, 2.0, 0.0, NAN);
    xrtSetErrorInfo(XERR_VALUE, "linalg.test", 0, "stale error");
    check_tolerance(a, b, 3.0, -b, ulp);
    printf("linalg lerp: %u cases, %u failures\n", cases, failures);
    return failures ? 1 : 0;
}

#ifdef __TINYC__
#include "../linalg_native.c"
#endif
