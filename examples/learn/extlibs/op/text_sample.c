#include <stdint.h>
#include <windows.h>

/* The lessons read this one sample in their own process. */
static const unsigned char sample[] = {'t', 'e', 'a', ':', 0xE7, 0xBA, 0xA2};

long long op_lesson_current_pid(void)
{
    return (long long)GetCurrentProcessId();
}

long long op_lesson_text_address(void)
{
    return (long long)(intptr_t)sample;
}

long long op_lesson_text_size(void)
{
    return (long long)sizeof sample;
}
