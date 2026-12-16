#include "test/support/module_product_memory.h"
#include <assert.h>
#include <stdio.h>
#ifndef XLIR_GENERATED_MODULE
#error An actual emitted module is required
#endif
#define main xl6GeneratedMain
#include XLIR_GENERATED_MODULE
#undef main
/* The emitter omits argc/argv when the program does not read arguments. */
static int invoke_no_args(int (*entry)(void)) { return entry(); }
static int invoke_with_args(int (*entry)(int, char **)) { return entry(0, NULL); }

int main(void)
{
    xl6ProductMemoryBegin(SIZE_MAX);
    /* Exercise the actual emitted executable entry, including its static
     * ownership catalog and cyclic module retirement, not a shortcut init. */
    int code = _Generic(&xl6GeneratedMain,
        int (*)(void): invoke_no_args,
        int (*)(int, char **): invoke_with_args)(&xl6GeneratedMain);
    assert(code==0 && !xrtGetError());
    assert(!xl6ProductMemoryEnd());xl6ProductMemoryVerify();
    puts("actual codec/compress/template language: init/main/fini lifetimes balanced");
    return 0;
}
