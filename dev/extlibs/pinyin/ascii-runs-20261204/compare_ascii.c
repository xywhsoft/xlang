/* 独立对照：同一 XRT owner，统计转写代码调用的解码和批量追加次数。 */
#define XRT_MODULE_BUFFER
#define XRT_MODULE_UNICODE
#include "xrt.h"
#include <stdio.h>
#include <string.h>

typedef char *(*convert_fn)(const char *, size_t);
char *old_convert(const char *, size_t);
char *old_initials(const char *, size_t);
char *xpinyin_convert_n(const char *, size_t);
char *xpinyin_initials_n(const char *, size_t);

static size_t appends, decodes;

bool counted_append(xbuffer *buffer, xbytesview data) {
    ++appends;
    return xrtBufferAppend(buffer, data);
}

xutfstatus counted_decode(xstrview text, uint32 *scalar, size_t *read) {
    ++decodes;
    return xrtUtf8Decode(text, scalar, read);
}

static int equal(convert_fn before, convert_fn after, const char *text, size_t len) {
    char *a = before(text, len), *b = after(text, len);
    int okay = a && b && strcmp(a, b) == 0;
    xrtFree(a);
    xrtFree(b);
    return okay;
}

static int measure(convert_fn before, convert_fn after, const char *text, size_t len, const char *name) {
    appends = decodes = 0;
    char *a = before(text, len);
    size_t old_appends = appends, old_decodes = decodes;
    appends = decodes = 0;
    char *b = after(text, len);
    int okay = a && b && memcmp(a, b, len + 1) == 0 && old_appends == len && old_decodes == len &&
               appends == 1 && decodes == 0;
    printf("%s: appends %zu -> %zu, decodes %zu -> %zu\n", name, old_appends, appends, old_decodes, decodes);
    xrtFree(a);
    xrtFree(b);
    return okay;
}

int main(void) {
    static const char *const joins[] = {"", "中", "龘", "😀", "A"};
    static char ascii[1024 * 1024 + 1];
    char mixed[32];
    unsigned checks = 0;

    /* 两端包含映射汉字、未知汉字、补充平面和 ASCII；枚举两个非零 ASCII 字节。 */
    for (unsigned l = 0; l < sizeof(joins) / sizeof(*joins); ++l)
        for (unsigned r = 0; r < sizeof(joins) / sizeof(*joins); ++r)
            for (int a = 1; a < 128; ++a)
                for (int b = 1; b < 128; ++b) {
                    int len = snprintf(mixed, sizeof(mixed), "%s%c%c%s", joins[l], a, b, joins[r]);
                    if (len < 0 || (size_t)len >= sizeof(mixed) ||
                        !equal(old_convert, xpinyin_convert_n, mixed, (size_t)len) ||
                        !equal(old_initials, xpinyin_initials_n, mixed, (size_t)len)) {
                        fprintf(stderr, "ASCII parity mismatch: %u/%u/%d/%d\n", l, r, a, b);
                        return 1;
                    }
                    checks += 2;
                }
    printf("ASCII mixed parity: %u results\n", checks);
    memset(ascii, 'a', sizeof(ascii) - 1);
    return !measure(old_convert, xpinyin_convert_n, ascii, sizeof(ascii) - 1, "convert") ||
           !measure(old_initials, xpinyin_initials_n, ascii, sizeof(ascii) - 1, "initials");
}
