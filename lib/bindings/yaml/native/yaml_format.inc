/* Build the entire value before passing an event to libfyaml. User text never
 * becomes a variadic argument list and no language string is borrowed between
 * calls. A failed conversion discards the whole temporary builder. */
typedef struct {
    char *data;
    size_t used, capacity, limit;
    const char *input;
    char pattern[];
} ScalarFormat;

enum { FORMAT_INVALID = -1, FORMAT_LIMIT = -2, FORMAT_FAILURE = -3 };
enum { FORMAT_TEXT = 1, FORMAT_INT, FORMAT_UINT, FORMAT_REAL };
enum { FORMAT_WIDTH = 4096 };

XL_YAML_API void *xl_yaml_format_open(const char *pattern, size_t length, size_t limit)
{
    if (!pattern || length > INT_MAX || limit > INT_MAX || memchr(pattern, 0, length)) return NULL;
    ScalarFormat *f = malloc(sizeof(*f) + length + 1);
    if (!f) return NULL;
    f->data = NULL;
    f->capacity = f->used = 0;
    f->limit = limit;
    memcpy(f->pattern, pattern, length);
    f->pattern[length] = 0;
    f->input = f->pattern;
    return f;
}

XL_YAML_API void xl_yaml_format_close(void *handle)
{
    ScalarFormat *f = handle;
    if (!f) return;
    free(f->data);
    free(f);
}

static int format_append(ScalarFormat *f, const char *text, size_t length)
{
    if (length > f->limit - f->used) return FORMAT_LIMIT;
    size_t needed = f->used + length + 1;
    if (needed > f->capacity) {
        size_t size = f->capacity ? 2 * f->capacity : 64;
        if (size < needed) size = needed;
        if (size > f->limit + 1) size = f->limit + 1;
        char *data = malloc(size);
        if (!data) return FORMAT_FAILURE;
        if (f->used) memcpy(data, f->data, f->used);
        free(f->data);
        f->data = data;
        f->capacity = size;
    }
    if (text) memcpy(f->data + f->used, text, length);
    else memset(f->data + f->used, ' ', length);
    f->used += length;
    f->data[f->used] = 0;
    return 0;
}

/* Leave the cursor at the next conversion or the final NUL. */
static int format_literal(ScalarFormat *f)
{
    for (;;) {
        const char *s = f->input;
        size_t len = strcspn(s, "%");
        bool escaped = s[len] && s[len + 1] == '%';
        int rc = format_append(f, s, len + escaped);
        if (rc) return rc;
        f->input += len + (escaped ? 2 : 0);
        if (!escaped) return 0;
    }
}

static int format_digits(const char **cursor)
{
    int value = 0;
    while (**cursor >= '0' && **cursor <= '9') {
        value = value * 10 + (**cursor - '0');
        ++*cursor;
        if (value > FORMAT_WIDTH) return -1;
    }
    return value;
}

static int format_decimal(char *out, size_t size, const char *spec, double value)
{
    int saved = errno;
#ifdef _WIN32
    _locale_t numeric = _create_locale(LC_NUMERIC, "C");
    if (!numeric) return -1;
    int n = _snprintf_l(out, size, spec, numeric, value);
    _free_locale(numeric);
#else
    locale_t numeric = newlocale(LC_NUMERIC_MASK, "C", (locale_t)0);
    if (!numeric) return -1;
    locale_t prior = uselocale(numeric);
    int n = prior ? snprintf(out, size, spec, value) : -1;
    if (prior) uselocale(prior);
    freelocale(numeric);
#endif
    errno = saved;
    return n;
}

XL_YAML_API int xl_yaml_format_arg(void *handle, int kind, const char *text, size_t length,
                                   long long integer, unsigned long long natural, double real)
{
    ScalarFormat *f = handle;
    int rc = format_literal(f);
    if (rc) return rc;
    const char *p = f->input;
    if (*p++ != '%') return FORMAT_INVALID;
    char flags[6] = {0};
    int count = 0;
    while (*p && strchr("-+ #0", *p)) {
        if (!strchr(flags, *p)) flags[count++] = *p;
        p++;
    }
    int width = format_digits(&p);
    if (width < 0) return FORMAT_INVALID;
    int precision = -1;
    if (*p == '.') {
        ++p;
        precision = format_digits(&p);
        if (precision < 0) return FORMAT_INVALID;
    }
    bool wide = p[0] == 'l' && p[1] == 'l';
    if (wide) p += 2;
    char code = *p;
    if (!code) return FORMAT_INVALID;
    f->input = p + 1;
    if (kind == FORMAT_TEXT) {
        if (code != 's' || wide || strspn(flags, "-") != (size_t)count ||
            !text || memchr(text, 0, length)) return FORMAT_INVALID;
        if (precision >= 0 && length > (size_t)precision) {
            length = (size_t)precision;
            while (length && ((unsigned char)text[length] & 0xc0) == 0x80) --length;
        }
        size_t pad = (size_t)width > length ? (size_t)width - length : 0;
        if (!count && pad && (rc = format_append(f, NULL, pad))) return rc;
        if ((rc = format_append(f, text, length))) return rc;
        return count && pad ? format_append(f, NULL, pad) : 0;
    }

    if (kind == FORMAT_INT) {
        if (!strchr("di", code) || strchr(flags, '#')) return FORMAT_INVALID;
    } else if (kind == FORMAT_UINT) {
        if (!strchr("uoxX", code) || strpbrk(flags, "+ ") ||
            (code == 'u' && strchr(flags, '#'))) return FORMAT_INVALID;
    } else if (kind == FORMAT_REAL) {
        if (wide || !strchr("fFeEgG", code) || !isfinite(real)) return FORMAT_INVALID;
    } else return FORMAT_INVALID;

    /* Regenerate the specifier from checked fields. Never pass the original
     * pattern, length modifiers or pointers to the CRT. */
    char spec[32], field[12] = "", scale[12] = "";
    if (width) snprintf(field, sizeof(field), "%d", width);
    if (precision >= 0) snprintf(scale, sizeof(scale), ".%d", precision);
    int n = snprintf(spec, sizeof(spec), "%%%s%s%s%s%c", flags, field, scale,
                     kind == FORMAT_REAL ? "" : "ll", code);
    if (n <= 0 || n >= (int)sizeof(spec)) return FORMAT_FAILURE;
    char result[FORMAT_WIDTH + DBL_MAX_10_EXP + 32];
    if (kind == FORMAT_INT) n = snprintf(result, sizeof(result), spec, integer);
    else if (kind == FORMAT_UINT) n = snprintf(result, sizeof(result), spec, natural);
    else n = format_decimal(result, sizeof(result), spec, real);
    if (n < 0 || n >= (int)sizeof(result)) return FORMAT_FAILURE;
    return format_append(f, result, (size_t)n);
}

XL_YAML_API int xl_yaml_format_take(void *handle, void **result)
{
    ScalarFormat *f = handle;
    *result = NULL;
    int rc = format_literal(f);
    if (rc) return rc;
    if (*f->input) return FORMAT_INVALID;
    *result = f->data;
    f->data = NULL;
    f->capacity = f->used = 0;
    return 0;
}
