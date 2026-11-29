#ifndef XLANG_LS_STDIO_TRANSPORT_H
#define XLANG_LS_STDIO_TRANSPORT_H

#include "protocol/lsp_wire.h"

typedef struct xls_stdio_reader xls_stdio_reader;
typedef void (*xls_stdio_end_proc)(void* user,const char* error);

/* Borrow the process stdin. Both callbacks run on the input thread. End is
   called once, with a borrowed error string on failure or NULL on EOF/stop. */
xls_stdio_reader* xlsStdioReaderStart(xide_lsp_owned_message_proc receive,
                                     xls_stdio_end_proc end,void* user);
/* The owner may stop with stdin still open. Joins before releasing user data. */
void xlsStdioReaderStop(xls_stdio_reader* reader);

/* A single owner writes complete frames to borrowed stdout. POSIX standalone
   callers must arrange SIGPIPE handling so a broken pipe returns an error. */
int xlsStdioWrite(const char* bytes,size_t length);

#endif
