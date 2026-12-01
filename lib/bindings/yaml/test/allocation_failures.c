#include "../native/yaml_binding.h"

#include <assert.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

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
    xl_yaml_close(document);
    puts("YAML binding allocation failures ok");
    return 0;
}
