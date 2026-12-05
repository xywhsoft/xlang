#include "src/runtime/xl6_deferred_cleanup.h"
#include <assert.h>

#ifndef XLIR_GENERATED_MODULE
#define XLIR_GENERATED_MODULE "../../build/test/xlir_borrowed_call_provenance.xlir.c"
#endif
#include XLIR_GENERATED_MODULE

static bool fail_cleanup(void)
{
    xvalue* nested = xrtValueInt(19);
    assert(nested && borrowed_box_safe_point(nested) == 19 && !xrtGetError());
    xrtValueRelease(nested);
    xerror* error = xrtErrorCreate(XERR_STATE, "borrowed-call", 17, "queued borrowed-box cleanup");
    assert(error);
    xrtSetErrorTake(error);
    return false;
}

int main(void)
{
    int status = -1;
    static XL6_DeferredCleanupV1 task = {.Run = fail_cleanup};
    assert(xl_script_main_noargs_checked_v1(&status) && status == 0 && !xrtGetError());
    assert(xlir_module_init());
    xvalue* input = xrtValueInt(47);
    assert(input);
    assert(borrowed_box_safe_point(input) == 47 && !xrtGetError());
    xl6DeferredCleanupScheduleV1(&task);
    assert(borrowed_box_safe_point(input) == 700 && !xrtGetError());
    assert(borrowed_box_safe_point(input) == 47 && !xrtGetError());
    assert(borrowed_group_verify() && !xrtGetError());
    assert(borrowed_group_safe_point(input, input) == 4747 && !xrtGetError());
    xl6DeferredCleanupScheduleV1(&task);
    assert(borrowed_group_safe_point(input, input) == 900 && !xrtGetError());
    assert(borrowed_group_safe_point(input, input) == 4747 && !xrtGetError());
    assert(borrowed_arithmetic_safe_point(input, input) == 94 && !xrtGetError());
    xl6DeferredCleanupScheduleV1(&task);
    assert(borrowed_arithmetic_safe_point(input, input) == 1100 && !xrtGetError());
    xvalue* zero = xrtValueInt(0);
    assert(zero);
    xl6DeferredCleanupScheduleV1(&task);
    assert(borrowed_arithmetic_failure(input, zero) == 47 && !xrtGetError());
    assert(borrowed_arithmetic_safe_point(input, input) == 94 && !xrtGetError());
    xvalue* text = xrtValueString((xstrview){"47", 2});
    assert(text && borrowed_arithmetic_safe_point(text, text) == 4747 && !xrtGetError());
    xl6DeferredCleanupScheduleV1(&task);
    assert(borrowed_arithmetic_safe_point(text, text) == 1100 && !xrtGetError());
    assert(borrowed_arithmetic_safe_point(text, text) == 4747 && !xrtGetError());
    xrtValueRelease(text);
    xrtValueRelease(zero);
    xrtValueRelease(input);
    xlir_module_fini();
    assert(!xrtGetError());
    return 0;
}
