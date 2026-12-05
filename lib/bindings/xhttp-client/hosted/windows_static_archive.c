#include "xlang_xhttp_client.h"
#include <stdio.h>

/* Provided by the matched xhttp static package in the final compiler. */
int xl6XhttpStaticSnprintf(char*, size_t, const char*, ...) __attribute__((format(gnu_printf, 3, 4)));
#undef snprintf
#define snprintf xl6XhttpStaticSnprintf

#include "xhttp_client.c"
