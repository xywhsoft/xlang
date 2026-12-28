/* 对照不同版本的公开 SVG 输出与分配次数。标准输出为 SVG，统计写到标准错误。 */
#define XRT_MODULE_VALUE_CONTAINER
#define XRT_MODULE_MEMORY_DEBUG
#include "xrt.h"
#include "barcode_native.h"
#include <stdio.h>
#include <string.h>

/* 从第一个失败点一直试到成功，不允许成功返回部分图形。 */
static int measure(const char *digits, bool upc, int height, int scale, int *histogram) {
    int limit;
    for (limit = 0; limit < 16; ++limit) {
        char *svg;
        bool fired;
        if (!xrtMemDebugFailAfter((unsigned)limit)) return 1;
        svg = xb_svg(digits, strlen(digits), upc, height, scale);
        fired = xrtMemDebugFailTriggered();
        xrtMemDebugFailClear();
        if (fired) {
            if (svg != NULL || !xrtGetError() || xrtErrorKind(xrtGetError()) != XERR_MEMORY)
                return 2;
            continue;
        }
        if (svg == NULL || xrtGetError() || limit == 0) return 3;
        ++histogram[limit];
        fputs(svg, stdout);
        xrtFree(svg);
        return ferror(stdout) ? 4 : 0;
    }
    return 5;
}

int main(void) {
    static const int sizes[] = {1, 2, 3, 9, 10, 99, 100, 999, 1000, 999999, 1000000};
    int histogram[16] = {0};
    int i;
    for (i = 0; i < 12; ++i) {
        char digits[] = "000638133393";
        const char *data = i < 10 ? digits : (i == 10 ? "03600029145" : "12345678901");
        size_t h, s;
        if (i < 10) digits[0] = (char)('0' + i);
        for (h = 0; h < sizeof(sizes) / sizeof(sizes[0]); ++h)
            for (s = 0; s < sizeof(sizes) / sizeof(sizes[0]); ++s) {
                int status = measure(data, i >= 10, sizes[h], sizes[s], histogram);
                if (status) return status;
            }
    }
    for (i = 0; i < 16; ++i)
        if (histogram[i]) fprintf(stderr, "%d allocations: %d\n", i, histogram[i]);
    return 0;
}
