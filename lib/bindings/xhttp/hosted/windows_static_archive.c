#include "xlang_xhttp.h"
#include <stdio.h>

/* The GCC-built archive uses the final compiler's C99 formatting boundary. */
int xl6XhttpStaticSnprintf(char*, size_t, const char*, ...) __attribute__((format(gnu_printf, 3, 4)));
#undef snprintf
#define snprintf xl6XhttpStaticSnprintf

#include "xhttp.c"
