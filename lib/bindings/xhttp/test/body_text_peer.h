#ifndef XHTTP_TEST_BODY_TEXT_H
#define XHTTP_TEST_BODY_TEXT_H

#include <__xl_runtime/xrt_decl.h>

void* xhttpTestOwnedText(xstrview value);
void xhttpTestFreeText(void* data);
int64_t xhttpTestReleasedText(void);

#endif
