#ifndef XLANG_XJWT_H
#define XLANG_XJWT_H

#include <xrt.h>

#define XJWT_MODULE_XJWT
#include "../vendor/xjwt.h"

/* Keep the null and packed call plans distinct in XLIR. Both call upstream. */
#define xl6XjwtVerifyWithCheck xjwtVerify
#define xl6XjwtClaimsValidWithCheck xjwtClaimsValid
#define xl6XjwtVerifyKeyWithCheck xjwtVerifyKey
#define xl6XjwtVerifyJwksWithCheck xjwtVerifyJwks

#endif
