#include "../native/yaml_binding.h"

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
    fail_allocation = 0;
    char *text = xl_yaml_token_copy(token);
    assert(text);
    xl_yaml_reader_close(reader);
    xl_yaml_free(text);
    puts("YAML binding allocation failures ok");
    return 0;
}
