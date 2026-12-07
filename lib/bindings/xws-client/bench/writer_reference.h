#ifndef XWS_CLIENT_WRITER_REFERENCE_H
#define XWS_CLIENT_WRITER_REFERENCE_H

#include "xlang_xws_connection.h"

typedef struct XwsWriterBenchHeap { uint64 Allocations, Reallocations; } XwsWriterBenchHeap;

void xwsBenchHeap(XwsWriterBenchHeap*);
bool xwsBenchWriteBatch(xwsconn*, int);

#endif
