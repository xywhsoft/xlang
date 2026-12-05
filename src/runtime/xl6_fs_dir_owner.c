#include "xl6_text_value.h"
#include "xl6_fs_snapshot.h"
XL6_TEXT_API void xl6_xrt_fs_dir_destroy(void* handle)
{
    xlir_fs_dir* owner=handle;xerror* prior=xrtTakeError();
    if(owner){if(owner->dir)(void)xrtDirClose(owner->dir);xrtFree(owner);}
    xrtClearError();xrtSetErrorTake(prior);
}
