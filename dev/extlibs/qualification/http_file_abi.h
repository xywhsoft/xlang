/* Match the AsyncFile and three c_ulonglong arguments in xhttp_body_file.xl.
 * Preinclude this declaration when compiling the native source on LP64, where
 * uint64_t and unsigned long long can have distinct C types. */
#define XRT_MODULE_ATOMIC
#define XRT_MODULE_FILE_ASYNC
#define XRT_MODULE_VALUE_CONTAINER
#define XRT_MODULE_FUTURE
#include <xrt.h>

extern void* xhttp_body_file_adopt_owner(
    xvalue* object, unsigned long long offset, unsigned long long length, unsigned long long readSize);
