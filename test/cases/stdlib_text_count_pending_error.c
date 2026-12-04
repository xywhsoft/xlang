#include <__xl_runtime/xrt_decl.h>

void seed_text_count_error(void)
{
    xrtSetErrorKind(XERR_RANGE);
}

bool take_text_count_error(void)
{
    bool preserved = xrtErrorKind(xrtGetError()) == XERR_RANGE;
    xrtClearError();
    return preserved;
}
