#ifndef XL6_TEST_STREAM_HANDOFF_H
#define XL6_TEST_STREAM_HANDOFF_H
#include <xrt.h>

bool tryTcpMove(xvalue*, xvalue*, int);
bool tryTlsMove(xvalue*, xvalue*, int);
#endif
