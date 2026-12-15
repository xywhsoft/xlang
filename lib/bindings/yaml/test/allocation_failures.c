#include "../native/yaml_binding.h"
#include "../include/yaml_io_abi.h"
#include "../include/yaml_stream_abi.h"

#include <assert.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fail_allocation;
static int call_count;

void *xl_yaml_test_malloc(size_t bytes)
{
    if (++call_count == fail_allocation) return NULL;
    return malloc(bytes);
}

void *xl_yaml_test_calloc(size_t items, size_t bytes)
{
    if (++call_count == fail_allocation) return NULL;
    return calloc(items, bytes);
}

static int references;
static bool can_hold;
static bool hold(const void *data)
{
    assert(data == &references);
    if (!can_hold) return false;
    references++;
    return true;
}

static bool drop(const void *data)
{
    assert(data == &references && references > 0);
    references--;
    return true;
}

static int empty_input(void *buffer, int capacity, void *context)
{
    assert(buffer && capacity > 0 && context == &references && references == 1);
    return 0;
}

static int complete_output(int kind, const char *text, size_t length, void *context)
{
    assert(kind >= 0 && text && context == &references && references == 1);
    return (int)length;
}

static void check_callbacks(void)
{
    XlYamlOwner owner = {.reference = {.Data = &references}, .Hold = hold, .Drop = drop};
    char byte = 'x';
    assert(xl_yaml_input_copy(&byte, 1, "xx", 2) == -2 && byte == 'x');
    assert(xl_yaml_input_copy(&byte, 1, "", 1) == -3 && byte == 'x');
    assert(xl_yaml_input_copy(&byte, 1, "y", 1) == 1 && byte == 'y');
    assert(xl_yaml_input_copy(&byte, 1, NULL, 0) == 0);
    can_hold = false;
    assert(!xl_yaml_reader_input(0, empty_input, &references, &owner));
    assert(!xl_yaml_writer_output(0, 0, complete_output, &references, &owner));
    assert(!references);
    can_hold = true;
    fail_allocation = call_count + 1;
    assert(!xl_yaml_reader_input(0, empty_input, &references, &owner));
    fail_allocation = call_count + 1;
    assert(!xl_yaml_writer_output(0, 0, complete_output, &references, &owner));
    fail_allocation = 0;
    assert(!xl_yaml_writer_output(0, ~0u, complete_output, &references, &owner));
    assert(!references);
    struct XlYamlReader *reader = xl_yaml_reader_input(0, empty_input, &references, &owner);
    assert(reader && references == 1);
    assert(xl_yaml_reader_token(reader));
    xl_yaml_reader_close(reader);
    assert(!references);
    void *writer = xl_yaml_writer_output(0, 0, complete_output, &references, &owner);
    assert(writer && references == 1);
    const char *handles[] = {"!ex!"}, *prefixes[] = {"tag:example.org,2026:"};
    for (int offset = 1; offset <= 2; ++offset) {
        fail_allocation = call_count + offset;
        assert(xl_yaml_writer_document(writer, 0, 1, 2, handles, prefixes, 1) < 0);
        assert(references == 1);
    }
    fail_allocation = 0;
    xl_yaml_writer_close(writer);
    assert(!references);
}

int main(void)
{
    const char source[] = "key: value\n";
    for (fail_allocation = 1; fail_allocation <= 2; ++fail_allocation) {
        call_count = 0;
        assert(!xl_yaml_open(source, sizeof(source) - 1));
        call_count = 0;
        assert(!xl_yaml_reader_open(source, sizeof(source) - 1, 0));
    }
    fail_allocation = 0;
    void *document = xl_yaml_open(source, sizeof(source) - 1);
    assert(xl_yaml_valid(document));
    void *node = xl_yaml_node(document, "/key", 4);
    assert(node && xl_yaml_scalar_length(node) == 5);
    fail_allocation = call_count + 1;
    assert(!xl_yaml_copy_scalar(node));
    fail_allocation = 0;
    void *scalar = xl_yaml_copy_scalar(node);
    assert(scalar);
    xl_yaml_free(scalar);

    fail_allocation = call_count + 1;
    assert(xl_yaml_replace_root(document, "[other]", 7) == -1);
    assert(xl_yaml_node(document, "/key", 4) == node);
    void *mapping = xl_yaml_node(document, "", 0);
    for (int offset = 1; offset <= 2; ++offset) {
        fail_allocation = call_count + offset;
        assert(xl_yaml_mapping_set(document, mapping, "key", 3, "changed", 7) == -1);
        assert(xl_yaml_node(document, "/key", 4) == node);
    }
    char tag[] = "!!str";
    fail_allocation = call_count + 1;
    assert(xl_yaml_node_set_tag(document, node, tag, sizeof(tag) - 1) == -1);
    assert(!xl_yaml_node_tag(node));
    fail_allocation = 0;
    assert(!xl_yaml_node_set_tag(document, node, tag, sizeof(tag) - 1));
    memset(tag, 'x', sizeof(tag));
    char *emitted = xl_yaml_emit(document);
    assert(emitted);
    xl_yaml_close(document);
    assert(strstr(emitted, "!!str"));
    xl_yaml_free(emitted);

    struct XlYamlReader *reader = xl_yaml_reader_open(source, sizeof(source) - 1, 0);
    assert(reader);
    struct fy_token *token = xl_yaml_reader_token(reader);
    assert(token);
    fail_allocation = call_count + 1;
    assert(!xl_yaml_token_copy(token));
    void *copy = &call_count;
    size_t length = 10;
    fail_allocation = call_count + 1;
    xl_yaml_token_snapshot(token, &copy, &length);
    assert(!copy && !length);
    fail_allocation = 0;
    char *text = xl_yaml_token_copy(token);
    assert(text);
    xl_yaml_reader_close(reader);
    xl_yaml_free(text);
    check_callbacks();
    puts("YAML binding allocation failures ok");
    return 0;
}
