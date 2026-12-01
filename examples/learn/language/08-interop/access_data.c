#include <stdio.h>
#include "lesson.h"

int main(void)
{
    printf("%lld\n", (long long)lesson_capacity);
    lesson_stock += 2;
    printf("%lld\n", (long long)lesson_stock);
    return 0;
}
