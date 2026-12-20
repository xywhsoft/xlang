// Force-include only when compiling the stream bridge for the fault tests.
#pragma once
#include <stdio.h>

int xl_yaml_test_flush(FILE *file);
int xl_yaml_test_close(FILE *file);
#define fflush xl_yaml_test_flush
#define fclose xl_yaml_test_close
