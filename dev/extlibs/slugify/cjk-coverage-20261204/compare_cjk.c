/* 从 Unicode Scripts 数据读取独立期望，逐个标量对照旧、新实现。 */
#define XRT_MODULE_UNICODE
#include "xrt.h"
#include <stdio.h>
#include <string.h>

char *old_slugify(const char *, long long);
char *xsl_slugify(const char *, long long);

static unsigned char keep[0x110000];

static int read_scripts(const char *path)
{
    FILE *file = fopen(path, "rb");
    char line[512];
    int valid = file && fgets(line, sizeof(line), file) && strstr(line, "Scripts-17.0.0.txt");
    unsigned selected = 0;
    while (valid && fgets(line, sizeof(line), file)) {
        unsigned lo, hi;
        char script[32], category[8];
        char *tail = strchr(line, ';');
        if (!tail || sscanf(tail + 1, " %31s # %7s", script, category) != 2) continue;
        if (sscanf(line, "%x..%x", &lo, &hi) != 2) {
            if (sscanf(line, "%x", &lo) != 1) continue;
            hi = lo;
        }
        if (hi >= sizeof(keep) || lo > hi) { valid = 0; break; }
        int phonetic = (!strcmp(script, "Hangul") || !strcmp(script, "Hiragana") || !strcmp(script, "Katakana")) &&
                       (category[0] == 'L' || category[0] == 'M');
        int ideographic = !strcmp(script, "Han") && lo >= 0x3000 && hi < 0x3040 &&
                          (!strcmp(category, "Lm") || !strcmp(category, "Nl"));
        int halfwidth_mark = !strcmp(script, "Common") && (lo == 0xff70 || lo == 0xff9e);
        if (phonetic || ideographic || halfwidth_mark) {
            memset(keep + lo, 1, hi - lo + 1);
            selected += hi - lo + 1;
        }
    }
    if (file) { valid = valid && !ferror(file); fclose(file); }
    printf("Unicode 17 selected: %u\n", selected);
    return valid && selected > 12000;
}

int main(int argc, char **argv)
{
    unsigned checked = 0, fixed = 0, failures = 0;
    if (argc != 2 || !read_scripts(argv[1])) return 1;
    for (uint32 cp = 1; cp < sizeof(keep); ++cp) {
        char text[7] = {'a'};
        if (cp >= 0xd800 && cp <= 0xdfff) continue;
        size_t len = xrtUtf8Encode(cp, text + 1) + 2;
        if (len == 2) return 1;
        text[len - 1] = 'b';
        char *before = old_slugify(text, (long long)len);
        char *after = xsl_slugify(text, (long long)len);
        if (!before || !after || strcmp(after, keep[cp] ? text : before)) {
            if (++failures <= 10) fprintf(stderr, "Unexpected output for U+%04x\n", (unsigned)cp);
        } else if (strcmp(before, after)) {
            ++fixed;
        }
        xrtFree(after);
        xrtFree(before);
        ++checked;
    }
    printf("CJK scalar comparison: %u checked, %u restored, %u unexpected\n", checked, fixed, failures);
    return !(checked == 1112063 && fixed > 0 && failures == 0);
}
