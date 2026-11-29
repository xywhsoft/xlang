#ifndef XLS_RUNTIME_HEAP_H
#define XLS_RUNTIME_HEAP_H

#include <xrt.h>

/* Select the standalone process backing before any XRT allocation or thread. */
void xlsRuntimeEnableIdleHeapPages(void);

/* Called by idle maintenance in the standalone language server. */
void xlsRuntimeTrimIdleHeap(const xcancel* cancel);

#endif
