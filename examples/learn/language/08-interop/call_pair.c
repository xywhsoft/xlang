#include <stdio.h>
#include "lesson.h"

int main(void)
{
    /* Use the result type declared in the generated header. */
    xlir_product_t13 result = lesson_sum_difference(5, 3);
    printf("%d\n%d\n", result.e0, result.e1);
    return 0;
}
