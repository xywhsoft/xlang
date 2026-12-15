/* Build with tcc_bootstrap -Bres/tcc/win64/x86_64 on Windows x64.
 * XRT uses successive return values to distinguish simultaneous pipes. */
#include <windows.h>
#include <stdint.h>

#define CHECK_STEP(counter, operation, expected) do { \
    if (operation(&(counter)) != (expected) || (counter) != (expected)) return __LINE__; \
} while (0)

int main(void)
{
    volatile SHORT small = -3;
    volatile LONG sequence = 0;
    volatile LONG64 large = INT64_C(1) << 40;
    CHECK_STEP(sequence, InterlockedIncrement, 1);
    CHECK_STEP(sequence, InterlockedIncrement, 2);
    CHECK_STEP(sequence, InterlockedIncrement, 3);
    CHECK_STEP(sequence, InterlockedDecrement, 2);
    CHECK_STEP(small, InterlockedIncrement16, -2);
    CHECK_STEP(small, InterlockedDecrement16, -3);
    CHECK_STEP(large, InterlockedIncrement64, (INT64_C(1) << 40) + 1);
    CHECK_STEP(large, InterlockedDecrement64, INT64_C(1) << 40);

    small = INT16_MAX;
    sequence = INT32_MAX;
    large = INT64_MAX;
    CHECK_STEP(small, InterlockedIncrement16, INT16_MIN);
    CHECK_STEP(small, InterlockedDecrement16, INT16_MAX);
    CHECK_STEP(sequence, InterlockedIncrement, INT32_MIN);
    CHECK_STEP(sequence, InterlockedDecrement, INT32_MAX);
    CHECK_STEP(large, InterlockedIncrement64, INT64_MIN);
    CHECK_STEP(large, InterlockedDecrement64, INT64_MAX);
    return 0;
}
