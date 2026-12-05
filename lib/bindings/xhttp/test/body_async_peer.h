#ifndef XHTTP_TEST_BODY_ASYNC_PEER_H
#define XHTTP_TEST_BODY_ASYNC_PEER_H

#include "xlang_xhttp_body.h"

int xhttpTestBodySource(int mode, xhttpbody** output);
bool xhttpTestBodyCancellationRequested(const xfuture*);

#endif
