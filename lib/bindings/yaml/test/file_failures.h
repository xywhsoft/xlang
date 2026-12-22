// Force-include only when compiling the stream bridge for the fault tests.
#pragma once
#include <stdio.h>

size_t xl_yaml_test_read(void *data, size_t size, size_t count, FILE *file);
#define fread xl_yaml_test_read
int xl_yaml_test_flush(FILE *file);
int xl_yaml_test_close(FILE *file);
#define fflush xl_yaml_test_flush
#define fclose xl_yaml_test_close

#include <libfyaml/libfyaml-align.h>
void *xl_yaml_test_align_alloc(size_t alignment, size_t size);
void *xl_yaml_test_cacheline_alloc(size_t size);
#define fy_align_alloc xl_yaml_test_align_alloc
#define fy_cacheline_alloc xl_yaml_test_cacheline_alloc

// Intercept only the stream bridge, leaving libfyaml and the test driver intact.
#define fy_document_iterator_create_cfg xl_yaml_test_iterator_create
#define fy_document_iterator_generate_next xl_yaml_test_iterator_next
#define fy_document_iterator_get_error xl_yaml_test_iterator_error
