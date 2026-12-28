/* Parse one libfyaml path and one assignment, with optional skipped fields. Never
 * forward a format string or an untyped output pointer to libc scanf. */
#include <errno.h>

enum {
    SCAN_BAD_FORMAT = -1, SCAN_RANGE = -2, SCAN_NOMEM = -3,
    SCAN_SKIP = 5,
    SCAN_STOP = 0, SCAN_SIGNED = 1, SCAN_UNSIGNED = 2, SCAN_REAL = 3, SCAN_BYTES = 4
};

typedef struct {
    size_t width;
    int bits;
    int suppressed;
    char conversion;
    unsigned char accepted[256];
} XlYamlSpec;

static int scan_space(unsigned char c)
{
    return c == ' ' || (c >= '\t' && c <= '\r');
}

static int scan_digit(unsigned char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return 16;
}

static const char *scan_set(XlYamlSpec *spec, const char *p, const char *end)
{
    int invert = p < end && *p == '^';
    if (invert) ++p;
    memset(spec->accepted, invert, sizeof(spec->accepted));
    if (p < end && *p == ']') {
        spec->accepted[']'] = !invert;
        ++p;
    }
    while (p < end && *p != ']') {
        unsigned first = (unsigned char)*p++, last = first;
        if (end - p >= 2 && *p == '-' && p[1] != ']') {
            last = (unsigned char)p[1];
            if (last < first) return NULL;
            p += 2;
        }
        for (unsigned i = first; i <= last; ++i) spec->accepted[i] = !invert;
    }
    return p < end ? p + 1 : NULL;
}

static const char *scan_spec(XlYamlSpec *spec, const char *p, const char *end)
{
    size_t width = 0;
    spec->suppressed = p < end && *p == '*';
    if (spec->suppressed) ++p;
    const char *digits = p;
    while (p < end && *p >= '0' && *p <= '9') {
        unsigned d = (unsigned)(*p++ - '0');
        if (width > (SIZE_MAX - d) / 10) return NULL;
        width = 10 * width + d;
    }
    if (p != digits && !width) return NULL;
    const char *length = p;
    spec->bits = 8 * sizeof(int);
    if (p < end && (*p == 'l' || *p == 'h')) {
        char first = *p++;
        int twice = p < end && *p == first;
        if (twice) ++p;
        spec->bits = first == 'h' ? (twice ? 8 : 16) : (twice ? 64 : 8 * sizeof(long));
    } else if (p < end && (*p == 'j' || *p == 't' || *p == 'z')) {
        spec->bits = *p++ == 'j' ? 64 : 8 * sizeof(size_t);
    }
    if (p == end || !*p) return NULL;
    char c = *p++;
    spec->width = width ? width : (c == 'c' ? 1 : SIZE_MAX);
    spec->conversion = c;
    if (strchr("diuoxX", c)) return p;
    if (strchr("fFeEgGaA", c)) {
        if (p - length == 1) spec->bits = 32;
        else if (p - length == 2 && *length == 'l') spec->bits = 64;
        else return NULL;
        return p;
    }
    if (p - length != 1) return NULL;
    if (c == '[') return scan_set(spec, p, end);
    return c == 's' || c == 'c' ? p : NULL;
}

static int scan_integer(const XlYamlSpec *spec, const char *p, size_t n, const char **cursor,
                        int64_t *s, uint64_t *u)
{
    char c = spec->conversion;
    int sign = c == 'd' || c == 'i';
    int negative = *p == '-';
    if (*p == '+' || negative) {
        ++p;
        if (!--n) return SCAN_STOP;
    }
    int base = c == 'o' ? 8 : (c == 'x' || c == 'X') ? 16 : 10;
    if (c == 'i' && *p == '0') base = 8;
    if ((c == 'i' || base == 16) && n > 2 && p[0] == '0' &&
        (p[1] == 'x' || p[1] == 'X') && scan_digit(p[2]) < 16) {
        base = 16;
        p += 2;
        n -= 2;
    }
    uint64_t mask = UINT64_MAX >> (64 - spec->bits);
    uint64_t max = sign ? (mask >> 1) + negative : mask;
    uint64_t value = 0;
    size_t i = 0;
    for (; i < n; ++i) {
        int digit = scan_digit(p[i]);
        if (digit >= base) break;
        if (spec->suppressed) continue;
        if (value > (max - digit) / base) return SCAN_RANGE;
        value = value * base + digit;
    }
    if (!i) return SCAN_STOP;
    *cursor = p + i;
    if (spec->suppressed) return SCAN_SKIP;
    if (!sign) {
        *u = negative ? (0 - value) & mask : value;
        return SCAN_UNSIGNED;
    }
    if (value > INT64_MAX) *s = INT64_MIN;
    else *s = negative ? -(int64_t)value : (int64_t)value;
    return SCAN_SIGNED;
}

static int scan_real(const XlYamlSpec *spec, const char *p, size_t n, const char **cursor, double *out)
{
    char local[128], *tail;
    if (n == SIZE_MAX) return SCAN_RANGE;
    char *text = n < sizeof(local) ? local : malloc(n + 1);
    if (!text) return SCAN_NOMEM;
    memcpy(text, p, n);
    text[n] = '\0';
    int previous = errno;
    errno = 0;
    double value = spec->bits == 32 ? (double)strtof(text, &tail) : strtod(text, &tail);
    int result = SCAN_STOP;
    if (tail != text) {
        *cursor = p + (tail - text);
        if (spec->suppressed) result = SCAN_SKIP;
        else if (errno == ERANGE) result = SCAN_RANGE;
        else {
            *out = value;
            result = SCAN_REAL;
        }
    }
    errno = previous;
    if (text != local) free(text);
    return result;
}

static int scan_value(const char **cursor, const char *stop, const XlYamlSpec *spec,
                      int64_t *s, uint64_t *u, double *real, xbytesview *bytes)
{
    const char *p = *cursor;
    if (!p) return SCAN_STOP;
    size_t n = (size_t)(stop - p);
    char c = spec->conversion;
    if (c != 'c' && c != '[') {
        while (n && scan_space(*p)) {
            ++p;
            --n;
        }
    }
    if (!n) return SCAN_STOP;
    if (n > spec->width) n = spec->width;
    if (strchr("diuoxX", c)) return scan_integer(spec, p, n, cursor, s, u);
    if (strchr("fFeEgGaA", c)) return scan_real(spec, p, n, cursor, real);
    size_t length = 0;
    if (c == 's') {
        while (length < n && !scan_space(p[length])) ++length;
    } else if (c == '[') {
        while (length < n && spec->accepted[(unsigned char)p[length]]) ++length;
    } else {
        if (n < spec->width) return SCAN_STOP;
        length = n;
    }
    if (!length) return SCAN_STOP;
    *cursor = p + length;
    if (spec->suppressed) return SCAN_SKIP;
    *bytes = (xbytesview){(const uint8_t *)p, length};
    return SCAN_BYTES;
}

XL_YAML_API void xl_yaml_scan_field_ex(struct fy_node *base, const char *format, size_t size, size_t offset, int exact,
                                    int *kind, size_t *next, int64_t *s, uint64_t *u, double *real, xbytesview *bytes)
{
    *kind = SCAN_BAD_FORMAT;
    *next = offset;
    *s = 0;
    *u = 0;
    *real = 0;
    *bytes = (xbytesview){(const uint8_t *)"", 0};
    if (!format || offset > size) return;
    const char *key = format + offset, *end = format + size;
    while (key < end && scan_space(*key)) ++key;
    if (key == end) {
        *kind = SCAN_STOP;
        return;
    }
    const char *percent = memchr(key, '%', (size_t)(end - key));
    if (!percent) return;
    const char *limit = percent;
    while (limit > key && scan_space(limit[-1])) --limit;
    struct fy_node *target = base;
    if (base && limit > key)
        target = fy_node_by_path(base, key, (size_t)(limit - key), FYNWF_DONT_FOLLOW);
    size_t length = 0;
    const char *cursor = target && fy_node_get_type(target) == FYNT_SCALAR
                       ? fy_node_get_scalar(target, &length) : NULL;
    const char *stop = cursor ? memchr(cursor, 0, length) : NULL;
    if (cursor && !stop) stop = cursor + length;

    // The SDK consumes one output pointer per path. Once an assignment
    // succeeds, scanf still returns one if a trailing literal or suppressed
    // conversion does not match. Exact mode requires the full scalar.
    const char *begin = cursor;
    int assigned = -1;
    int64_t integer = 0;
    uint64_t natural = 0;
    double number = 0;
    xbytesview view = *bytes;
    for (;;) {
        XlYamlSpec spec;
        const char *after = scan_spec(&spec, percent + 1, end);
        if (!after || (!spec.suppressed && assigned >= 0)) return;
        int result = scan_value(&cursor, stop, &spec, &integer, &natural, &number, &view);
        if (result < 0) {
            *kind = result;
            return;
        }
        if (!spec.suppressed) assigned = result;
        // Keep validating the rest of this group after a mismatch.
        if (result == SCAN_STOP) cursor = NULL;
        percent = after;
        while (percent < end && !scan_space(*percent)) {
            if (*percent == '%') {
                if (end - percent < 2 || percent[1] != '%') break;
                ++percent;
            }
            if (cursor && cursor < stop && *cursor == *percent) ++cursor;
            else cursor = NULL;
            ++percent;
        }
        if (percent == end || *percent != '%') break;
    }
    if (assigned < 0) return;
    *next = (size_t)(percent - format);
    if (!assigned || (exact && (!cursor || (size_t)(cursor - begin) != length))) {
        *kind = SCAN_STOP;
        return;
    }
    *kind = assigned;
    *s = integer;
    *u = natural;
    *real = number;
    *bytes = view;
}

XL_YAML_API void xl_yaml_scan_field(struct fy_node *base, const char *format, size_t size, size_t offset,
                                    int *kind, size_t *next, int64_t *s, uint64_t *u, double *real, xbytesview *bytes)
{
    xl_yaml_scan_field_ex(base, format, size, offset, 0, kind, next, s, u, real, bytes);
}
