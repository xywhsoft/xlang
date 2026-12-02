#define XRT_MODULE_MATH
#define XRT_MODULE_VALUE_CONTAINER
#include "xrt.h"
#include "../include/linalg_native.h"
#include <math.h>
#include <stdio.h>

int main(void)
{
    /* 传感器斜率按大单位表达；外推结果除以原单位后仍可用。 */
    double unit = ldexp(1.0, 1023);
    double start = unit, end = unit * 0.5;
    double future = xlin_lerp(start, end, 4.0) / unit;
    double past = xlin_lerp(end, start, -3.0) / unit;
    if (future != -1.0 || past != future) return 1;
    printf("forward: %.0f\nbackward: %.0f\n", future, past);
    return ferror(stdout) ? 1 : 0;
}

#ifdef __TINYC__
#include "../linalg_native.c"
#endif
