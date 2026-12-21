// Force-include only when compiling the stream bridge for the fault tests.
#pragma once
#include <stdio.h>

int xl_yaml_test_flush(FILE *file);
int xl_yaml_test_close(FILE *file);
#define fflush xl_yaml_test_flush
#define fclose xl_yaml_test_close

// Intercept only the stream bridge, leaving libfyaml and the test driver intact.
#define fy_document_iterator_create_cfg xl_yaml_test_iterator_create
#define fy_document_iterator_generate_next xl_yaml_test_iterator_next
#define fy_document_iterator_get_error xl_yaml_test_iterator_error
