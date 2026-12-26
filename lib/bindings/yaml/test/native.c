#include "../native/yaml_binding.h"

#include "../include/yaml_stream_abi.h"

#include <float.h>
#include <locale.h>
#include <math.h>
#include <stdlib.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

XL_YAML_API int xl_yaml_writer_end_document(struct fy_emitter *emitter, int implicit);
XL_YAML_API char *xl_yaml_writer_finish(struct fy_emitter *emitter);

static char *write_real(double input, int decimals)
{
    struct fy_emitter *writer = xl_yaml_writer_open(0);
    assert(writer && !xl_yaml_writer_document(writer, 1, 0, 0, NULL, NULL, 0));
    assert(!xl_yaml_writer_real(writer, input, decimals, NULL, NULL));
    assert(!xl_yaml_writer_end_document(writer, 1));
    char *text = xl_yaml_writer_finish(writer);
    xl_yaml_writer_close(writer);
    assert(text);
    return text;
}

static void round_trip_real(double input)
{
    char *text = write_real(input, -1);
    char *end = NULL;
    double parsed = strtod(text, &end);
    assert(end != text && end[strspn(end, " \r\n")] == 0);
    assert(!memcmp(&input, &parsed, sizeof(input)));
    xl_yaml_free(text);
}

static void test_real_scalars(void)
{
    round_trip_real(-0.0);
    round_trip_real(DBL_TRUE_MIN);
    round_trip_real(DBL_MIN);
    round_trip_real(DBL_MAX);
    char *longest = write_real(-DBL_MAX, 17);
    assert(strlen(longest) >= 328 && longest[310] == '.');
    xl_yaml_free(longest);

    /* Also exercise rounding near both ends of the normal exponent range. */
    uint64_t bits = 1;
    for (int n = 0; n < 4096; ++n) {
        bits = bits * UINT64_C(6364136223846793005) + 17;
        double value;
        memcpy(&value, &bits, sizeof(value));
        if (isfinite(value)) round_trip_real(value);
    }

    /* Only the standalone test process changes its global numeric locale.
     * Minimal Linux guests may ship just the C locale. */
    if (setlocale(LC_NUMERIC, "de_DE.UTF-8") || setlocale(LC_NUMERIC, "German_Germany.1252")) {
        assert(!strcmp(localeconv()->decimal_point, ","));
        char *text = write_real(17.25, 3);
        assert(!strncmp(text, "17.250", 6));
        assert(!strcmp(localeconv()->decimal_point, ","));
        xl_yaml_free(text);
        assert(setlocale(LC_NUMERIC, "C"));
    }
}

static void test_document_family(void)
{
    void *parent = xl_yaml_open("job: day", 8);
    void *child = xl_yaml_open("n: 4", 4);
    void *extra = xl_yaml_open("n: 5", 4);
    assert(xl_yaml_valid(parent) && xl_yaml_valid(child) && xl_yaml_valid(extra));
    xl_yaml_close_with(parent, parent);
    xl_yaml_close_with(NULL, child);
    assert(xl_yaml_valid(parent) && xl_yaml_valid(child));
    xl_yaml_close_with(parent, child);
    xl_yaml_close_with(parent, child);
    xl_yaml_close_with(parent, extra);
    assert(xl_yaml_valid(parent) && !xl_yaml_valid(child) && !xl_yaml_valid(extra));
    xl_yaml_close(parent);
    xl_yaml_close(child);
    xl_yaml_close(extra);
}

int main(void)
{
    test_real_scalars();
    test_document_family();
    char source[] = "root: [\"a\\0b\", two]\n";
    void *document = xl_yaml_open(source, sizeof(source) - 1);
    assert(xl_yaml_valid(document));
    memset(source, 'x', sizeof(source));
    assert(xl_yaml_kind(xl_yaml_node(document, "", 0)) == 2);
    assert(xl_yaml_count(xl_yaml_node(document, "/root", 5)) == 2);
    void *node = xl_yaml_node(document, "/root/0", 7);
    assert(xl_yaml_kind(node) == 0);
    assert(xl_yaml_scalar_length(node) == 3);
    void *scalar = xl_yaml_copy_scalar(node);
    void *emitted = xl_yaml_emit(document);
    assert(scalar && emitted);
    xl_yaml_close(document);
    assert(memcmp(scalar, "a\0b", 4) == 0);
    xl_yaml_free(scalar);
    document = xl_yaml_open(emitted, strlen(emitted));
    xl_yaml_free(emitted);
    assert(xl_yaml_valid(document));
    assert(xl_yaml_count(xl_yaml_node(document, "/root", 5)) == 2);
    xl_yaml_close(document);

    const char malformed[] = "key: [unterminated\n";
    const char multiple[] = "---\nx: 1\n---\ny: 2\n";
    const char duplicate[] = "x: 1\nx: 2\n";
    const char nul[] = "x: a\0b\n";
    const char *invalid[] = {malformed, multiple, duplicate, nul};
    const size_t lengths[] = {sizeof(malformed), sizeof(multiple), sizeof(duplicate), sizeof(nul)};
    for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); ++i) {
        document = xl_yaml_open(invalid[i], lengths[i] - 1);
        assert(document && !xl_yaml_valid(document));
        assert(xl_yaml_error(document)[0]);
        assert(!xl_yaml_emit(document));
        xl_yaml_close(document);
    }

    char deep[16385];
    memset(deep, '[', 8192);
    deep[8192] = '1';
    memset(deep + 8193, ']', 8192);
    document = xl_yaml_open(deep, sizeof(deep));
    assert(document && !xl_yaml_valid(document));
    assert(xl_yaml_error(document)[0]);
    xl_yaml_close(document);
    puts("YAML C boundaries ok");
    return 0;
}
