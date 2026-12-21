#pragma once

#include "../include/freetype_attachment_abi.h"

struct xl_ft_attachment_request {
    FT_Byte *destination;
    FT_ULong offset, count, available, written;
};
