#include <stddef.h>

int abi_probe(void)
{
    return (int)(sizeof(long) * 100 + sizeof(wchar_t) * 10 + sizeof(void*));
}
