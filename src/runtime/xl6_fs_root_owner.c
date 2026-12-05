#include "xl6_text_value.h"
#include "xl6_fs_resource.h"
XL6_TEXT_API void xl6_xrt_fs_root_destroy(void* handle)
{
    xlir_fs_root* owner=handle;xerror* prior=xrtTakeError();
    if(owner){if(owner->root)(void)xrtRootClose(owner->root);xrtFree(owner);}
    xrtClearError();xrtSetErrorTake(prior);
}
