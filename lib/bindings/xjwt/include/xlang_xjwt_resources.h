#ifndef XLANG_XJWT_RESOURCES_H
#define XLANG_XJWT_RESOURCES_H

#include "xlang_xjwt.h"
#include <__xl_runtime/xl6_foreign_view.h>

extern const XL6_ForeignViewDescriptorV1 xl6XjwtKeyPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6XjwtJwksPolicy;
int xl6XjwtParseKey(const char* pem, xjwtkey** output);
int xl6XjwtParseJwks(const char* json, xjwtjwks** output);

#endif
