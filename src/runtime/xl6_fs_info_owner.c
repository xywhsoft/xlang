#include "xl6_text_value.h"
#include "xl6_fs_snapshot.h"
XL6_TEXT_API void xl6_xrt_fs_info_destroy(void* handle)
{ xlir_fs_info_drop(handle); }
