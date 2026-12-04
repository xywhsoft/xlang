#ifndef XL6_IO_HANDLE_H
#define XL6_IO_HANDLE_H
#include "xl6_io_path.h"
/* Closed private factory provenance. Unknown/host streams are not certified.
 * contextOwner describes the ONE reference actually owned by a unique native
 * callback context; it is borrowed graph metadata, never an extra retain or a
 * fabricated reference-counted node. Move/close it with the native stream. */
enum { XL6_IO_ORIGIN_UNKNOWN=0, XL6_IO_ORIGIN_BUILTIN=1, XL6_IO_ORIGIN_PROCESS=2 };
typedef struct xlir_io_reader { xreader* stream; unsigned origin; xrtownershipref contextOwner; } xlir_io_reader;
typedef struct xlir_io_writer { xwriter* stream; void* owner; void (*drop)(void*); unsigned origin; xrtownershipref contextOwner; } xlir_io_writer;

static inline bool xl6IoContextTrace(unsigned origin,const void* stream,xrtownershipref owner,
    xrtownershipvisitor visit,void* context)
{
    if(!visit)return false;
    if(origin==XL6_IO_ORIGIN_BUILTIN || (origin==XL6_IO_ORIGIN_PROCESS && !stream))
        return !owner.Data && !owner.Ops;
    return origin==XL6_IO_ORIGIN_PROCESS && owner.Data && owner.Ops && visit(owner,context);
}
static inline bool xlir_io_count(int64_t limit, size_t actual, size_t* size)
{ if (limit < -1) { xrtSetErrorKind(XERR_RANGE); return false; }
  *size = limit >= 0 && (uint64_t)limit < actual ? (size_t)limit : actual; return true; }

static inline void* xlir_io_reader_take(xreader* stream)
{ xlir_io_reader* r; xerror* error;
  if (stream == NULL) return NULL;
  r = (xlir_io_reader*)xrtCalloc(1, sizeof(*r));
  if (r == NULL) { error = xrtTakeError(); (void)xrtReaderDestroy(stream);
    xl6IoRestoreFailure(error); return NULL; }
  r->stream = stream; r->origin=XL6_IO_ORIGIN_BUILTIN; return r; }

static inline void* xlir_io_writer_take(xwriter* stream, void* owner, void (*drop)(void*))
{ xlir_io_writer* w; xerror* error;
  if (stream == NULL) { error = xrtTakeError(); if (drop != NULL) { drop(owner); }
    xl6IoRestoreFailure(error); return NULL; }
  w = (xlir_io_writer*)xrtCalloc(1, sizeof(*w));
  if (w == NULL) { error = xrtTakeError(); (void)xrtWriterDestroy(stream);
    if (drop != NULL) { drop(owner); } xl6IoRestoreFailure(error); return NULL; }
  w->stream = stream; w->owner = owner; w->drop = drop;
  w->origin=XL6_IO_ORIGIN_BUILTIN; return w; }

#endif
