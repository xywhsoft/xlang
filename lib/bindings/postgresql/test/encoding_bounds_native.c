#ifndef _WIN32
#define _DEFAULT_SOURCE
#endif
#include "pg_binding.h"

#include <libpq-fe.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <sys/mman.h>
#include <unistd.h>
#endif

int main(void)
{
#ifdef _WIN32
    SYSTEM_INFO info;
    GetSystemInfo(&info);
    size_t page_size = info.dwPageSize;
    char *memory = VirtualAlloc(NULL, 2 * page_size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    DWORD old_protection;
    assert(memory && VirtualProtect(memory + page_size, page_size, PAGE_NOACCESS, &old_protection));
#else
    size_t page_size = (size_t)sysconf(_SC_PAGESIZE);
    char *memory = mmap(NULL, 2 * page_size, PROT_READ | PROT_WRITE,
                        MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    assert(memory != MAP_FAILED && mprotect(memory + page_size, page_size, PROT_NONE) == 0);
#endif

    const unsigned char seconds[] = {0, 0x30, 0x80, 0xa0};
    char *boundary = memory + page_size;
    int encodings = 0;
    for (int encoding = 0; *pg_encoding_to_char(encoding); ++encoding) {
        ++encodings;
        for (unsigned first = 0; first < 256; ++first) {
            for (size_t second = 0; second < sizeof(seconds); ++second) {
                const char sample[] = {(char)first, (char)seconds[second], (char)0xa0, (char)0x30};
                for (size_t length = 0; length <= sizeof(sample); ++length) {
                    char expected[sizeof(sample) + 1] = {0};
                    char *actual = boundary - length;
                    if (length) {
                        memcpy(actual, sample, length);
                        memcpy(expected, sample, length);
                    }
                    assert(xl_pg_mb_length(actual, length, encoding) == PQmblen(expected, encoding));
                    assert(xl_pg_mb_length_bounded(actual, length, encoding) == PQmblenBounded(expected, encoding));
                    assert(xl_pg_display_width(actual, length, encoding) == PQdsplen(expected, encoding));
                }
            }
        }
    }
    assert(encodings >= 40 && xl_pg_mb_length(NULL, 1, 0) == -1);
    assert(xl_pg_mb_length_bounded(NULL, 1, 0) == -1 && xl_pg_display_width(NULL, 1, 0) == -1);
    assert(xl_pg_ping_params(NULL, NULL, 0, 0) == PQPING_NO_ATTEMPT);
    const char *keywords[] = {"dbname"};
    const char *values[] = {"xlang_test"};
    assert(xl_pg_ping_params(keywords, values, 1, 1) == PQPING_NO_ATTEMPT);
    assert(PQPING_OK == 0 && PQPING_REJECT == 1 && PQPING_NO_RESPONSE == 2 && PQPING_NO_ATTEMPT == 3);

#ifdef _WIN32
    assert(VirtualFree(memory, 0, MEM_RELEASE));
#else
    assert(munmap(memory, 2 * page_size) == 0);
#endif
    printf("PostgreSQL guarded encoding bounds ok (%d encodings)\n", encodings);
    return 0;
}
