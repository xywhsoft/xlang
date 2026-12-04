#include "pg_binding.h"

#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    char guarded[] = {'L', '?', 'R'};
    char *byte = guarded + 1;
    size_t oversized = (size_t)INT_MAX + 1;

    assert(xl_pg_legacy_cancel(NULL, NULL, 0) == 0);
    assert(xl_pg_legacy_cancel(NULL, byte, oversized) == 0 && *byte == '?');
    assert(xl_pg_legacy_cancel(NULL, byte, 1) == 0);
    assert(guarded[0] == 'L' && *byte == '\0' && guarded[2] == 'R');
    char diagnostic[256];
    assert(xl_pg_legacy_cancel(NULL, diagnostic, sizeof(diagnostic)) == 0);
    assert(strstr(diagnostic, "no cancel object") != NULL);

    *byte = '?';
    assert(xl_pg_legacy_get_copy_line(NULL, byte, oversized) == EOF);
    assert(xl_pg_legacy_get_copy_line_async(NULL, byte, oversized) == -1);
    assert(xl_pg_legacy_put_copy_bytes(NULL, byte, oversized) == EOF);
    assert(guarded[0] == 'L' && *byte == '?' && guarded[2] == 'R');
    assert(xl_pg_legacy_get_copy_line(NULL, NULL, 0) == EOF);
    assert(xl_pg_legacy_get_copy_line_async(NULL, NULL, 0) == -1);
    assert(xl_pg_legacy_put_copy_bytes(NULL, NULL, 0) == EOF);
    assert(xl_pg_legacy_get_copy_line(NULL, byte, 1) == EOF);
    assert(guarded[0] == 'L' && *byte == '\0' && guarded[2] == 'R');
    puts("PostgreSQL legacy native buffer boundaries ok");
    return 0;
}
