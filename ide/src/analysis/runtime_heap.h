#ifndef XLS_RUNTIME_HEAP_H
#define XLS_RUNTIME_HEAP_H

#include <xrt.h>

/* Called by idle maintenance in the standalone language server. */
void xlsRuntimeTrimIdleHeap(const xcancel* cancel);

#endif
