/* Parse a single libfyaml-style "relative path %conversion" field. Never
 * forward a format string or an untyped output pointer to libc scanf. */
#include <errno.h>

enum {
    SCAN_BAD_FORMAT = -1, SCAN_RANGE = -2, SCAN_NOMEM = -3,
    SCAN_STOP = 0, SCAN_SIGNED = 1, SCAN_UNSIGNED = 2, SCAN_REAL = 3, SCAN_BYTES = 4
};

typedef struct {
    size_t width;
    int bits;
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

static int scan_integer(const XlYamlSpec *spec, const char *p, size_t n, int64_t *s, uint64_t *u)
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
        if (value > (max - digit) / base) return SCAN_RANGE;
        value = value * base + digit;
    }
    if (!i) return SCAN_STOP;
    if (!sign) {
        *u = negative ? (0 - value) & mask : value;
        return SCAN_UNSIGNED;
    }
    if (value > INT64_MAX) *s = INT64_MIN;
    else *s = negative ? -(int64_t)value : (int64_t)value;
    return SCAN_SIGNED;
}

static int scan_real(const XlYamlSpec *spec, const char *p, size_t n, double *out)
{
    char local[128], *tail;
    if (n == SIZE_MAX) return SCAN_RANGE;
    char *text = n < sizeof(local) ? local : malloc(n + 1);
    if (!text) return SCAN_NOMEM;
    memcpy(text, p, n);
    text[n] = '\0';
    int previous = errno;
    errno = 0;
    *out = spec->bits == 32 ? (double)strtof(text, &tail) : strtod(text, &tail);
    int result = tail == text ? SCAN_STOP : errno == ERANGE ? SCAN_RANGE : SCAN_REAL;
    errno = previous;
    if (text != local) free(text);
    return result;
}

static int scan_value(struct fy_node *node, const XlYamlSpec *spec,
                      int64_t *s, uint64_t *u, double *real, xbytesview *bytes)
{
    if (!node || fy_node_get_type(node) != FYNT_SCALAR) return SCAN_STOP;
    size_t n = 0;
    const char *p = fy_node_get_scalar(node, &n);
    if (!p || !n) return SCAN_STOP;
    const char *zero = memchr(p, 0, n);
    if (zero) n = (size_t)(zero - p);
    char c = spec->conversion;
    if (c != 'c' && c != '[') {
        while (n && scan_space(*p)) {
            ++p;
            --n;
        }
    }
    if (!n) return SCAN_STOP;
    if (n > spec->width) n = spec->width;
    if (strchr("diuoxX", c)) return scan_integer(spec, p, n, s, u);
    if (strchr("fFeEgGaA", c)) return scan_real(spec, p, n, real);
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
    *bytes = (xbytesview){(const uint8_t *)p, length};
    return SCAN_BYTES;
}

XL_YAML_API void xl_yaml_scan_field(struct fy_node *base, const char *format, size_t size, size_t offset,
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
    XlYamlSpec spec;
    const char *after = scan_spec(&spec, percent + 1, end);
    if (!after || (after < end && !scan_space(*after))) return;
    struct fy_node *target = base;
    if (base && limit > key)
        target = fy_node_by_path(base, key, (size_t)(limit - key), FYNWF_DONT_FOLLOW);
    *kind = scan_value(target, &spec, s, u, real, bytes);
    *next = (size_t)(after - format);
}
