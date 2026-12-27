/* Build the entire value before passing an event to libfyaml. User text never
 * becomes a variadic argument list and no language string is borrowed between
 * calls. A failed conversion discards the whole temporary builder. */
typedef struct {
    char flags[6], code;
    int width, precision;
    int width_arg, precision_arg, value_arg;
    bool wide;
} ScalarField;

typedef struct {
    ScalarField field;
    unsigned char *seen;
    size_t arguments, consumed;
    int selected;
    bool selecting;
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
    memset(f, 0, sizeof(*f));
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
    free(f->seen);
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

/* A positive slot is explicit. Zero consumes the next argument in order.
 * Digits with no dollar belong to the field width and are left untouched. */
static int format_position(const char **cursor)
{
    const char *p = *cursor;
    int slot = 0;
    while (*p >= '0' && *p <= '9') {
        int digit = *p++ - '0';
        if (slot > (INT_MAX - digit) / 10) return FORMAT_INVALID;
        slot = slot * 10 + digit;
    }
    if (*p != '$') return 0;
    if (!slot) return FORMAT_INVALID;
    *cursor = p + 1;
    return slot;
}

static int format_field(ScalarFormat *f)
{
    int rc = format_literal(f);
    if (rc) return rc;
    const char *p = f->input;
    if (!*p) return 0;
    ++p; /* '%' */
    ScalarField field = {.width_arg = -1, .precision_arg = -1, .precision = -1};
    field.value_arg = format_position(&p);
    if (field.value_arg < 0) return FORMAT_INVALID;
    int count = 0;
    while (*p && strchr("-+ #0", *p)) {
        if (!strchr(field.flags, *p)) field.flags[count++] = *p;
        p++;
    }
    if (*p == '*') {
        ++p;
        field.width_arg = format_position(&p);
        if (field.width_arg < 0 || ((field.width_arg > 0) != (field.value_arg > 0))) return FORMAT_INVALID;
    } else {
        field.width = format_digits(&p);
        if (field.width < 0) return FORMAT_INVALID;
    }
    if (*p == '.') {
        ++p;
        if (*p == '*') {
            ++p;
            field.precision_arg = format_position(&p);
            if (field.precision_arg < 0 || ((field.precision_arg > 0) != (field.value_arg > 0))) return FORMAT_INVALID;
        } else {
            field.precision = format_digits(&p);
            if (field.precision < 0) return FORMAT_INVALID;
        }
    }
    field.wide = p[0] == 'l' && p[1] == 'l';
    if (field.wide) p += 2;
    if (!*p || !strchr("sdiuoxXfFeEgG", *p)) return FORMAT_INVALID;
    field.code = *p;
    f->field = field;
    f->input = p + 1;
    return 1;
}

/* Request width, precision and value in turn. Ask the caller again for a
 * repeated position, so the builder never stores a borrowed xlang string. */
XL_YAML_API int xl_yaml_format_next(void *handle, size_t arguments)
{
    ScalarFormat *f = handle;
    if (!f || arguments > INT_MAX || (f->selecting && f->arguments != arguments))
        return FORMAT_INVALID;
    f->selecting = true;
    f->arguments = arguments;
    if (f->selected) return f->selected;
    if (!f->field.code) {
        int rc = format_field(f);
        if (rc < 0) return rc;
        if (!rc) return f->consumed == arguments ? 0 : FORMAT_INVALID;
    }
    ScalarField *field = &f->field;
    int slot = field->width_arg >= 0 ? field->width_arg :
               field->precision_arg >= 0 ? field->precision_arg : field->value_arg;
    if (!slot) {
        if (f->seen || f->consumed == arguments) return FORMAT_INVALID;
        slot = (int)++f->consumed;
    } else {
        if ((size_t)slot > arguments) return FORMAT_INVALID;
        if (!f->seen) {
            if (f->consumed || arguments > strlen(f->pattern)) return FORMAT_INVALID;
            f->seen = malloc(arguments);
            if (!f->seen) return FORMAT_FAILURE;
            memset(f->seen, 0, arguments);
        }
        if (!f->seen[slot - 1]) {
            f->seen[slot - 1] = 1;
            ++f->consumed;
        }
    }
    f->selected = slot;
    return slot;
}

XL_YAML_API int xl_yaml_format_arg(void *handle, int kind, const char *text, size_t length,
                                   long long integer, unsigned long long natural, double real)
{
    ScalarFormat *f = handle;
    if (!f || (f->selecting && !f->selected)) return FORMAT_INVALID;
    ScalarField *field = &f->field;
    if (!f->selecting) {
        /* Keep the original sequential ABI for callers passing fixed fields. */
        int rc = format_field(f);
        if (rc < 0) return rc;
        if (!rc || field->value_arg || field->width_arg >= 0 || field->precision_arg >= 0)
            return FORMAT_INVALID;
    }
    f->selected = 0;
    if (field->width_arg >= 0) {
        if (kind != FORMAT_INT || integer < -FORMAT_WIDTH || integer > FORMAT_WIDTH)
            return FORMAT_INVALID;
        if (integer < 0 && !strchr(field->flags, '-')) field->flags[strlen(field->flags)] = '-';
        field->width = integer < 0 ? -(int)integer : (int)integer;
        field->width_arg = -1;
        return 0;
    }
    if (field->precision_arg >= 0) {
        if (kind != FORMAT_INT || integer > FORMAT_WIDTH) return FORMAT_INVALID;
        field->precision = integer < 0 ? -1 : (int)integer;
        field->precision_arg = -1;
        return 0;
    }
    int rc, width = field->width, precision = field->precision;
    const char *flags = field->flags;
    char code = field->code;
    bool wide = field->wide;
    field->code = 0;
    if (kind == FORMAT_TEXT) {
        if (code != 's' || wide || strspn(flags, "-") != strlen(flags) ||
            !text || memchr(text, 0, length)) return FORMAT_INVALID;
        if (precision >= 0 && length > (size_t)precision) {
            length = (size_t)precision;
            while (length && ((unsigned char)text[length] & 0xc0) == 0x80) --length;
        }
        size_t pad = (size_t)width > length ? (size_t)width - length : 0;
        if (!flags[0] && pad && (rc = format_append(f, NULL, pad))) return rc;
        if ((rc = format_append(f, text, length))) return rc;
        return flags[0] && pad ? format_append(f, NULL, pad) : 0;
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
    char spec[32], columns[12] = "", scale[12] = "";
    if (width) snprintf(columns, sizeof(columns), "%d", width);
    if (precision >= 0) snprintf(scale, sizeof(scale), ".%d", precision);
    int n = snprintf(spec, sizeof(spec), "%%%s%s%s%s%c", flags, columns, scale,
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
    if (!f || f->field.code || (f->selecting && f->consumed != f->arguments)) return FORMAT_INVALID;
    int rc = format_literal(f);
    if (rc) return rc;
    if (*f->input) return FORMAT_INVALID;
    *result = f->data;
    f->data = NULL;
    f->capacity = f->used = 0;
    return 0;
}
