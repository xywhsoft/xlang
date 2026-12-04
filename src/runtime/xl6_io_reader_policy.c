#include "xl6_io_private.inc"

/* Native IO and its callback context are uniquely owned, not RC nodes. Trace
 * through that private ownership to the actual shared Process wrapper. */
static bool readerTrace(const xvalue* value,xrtownershipvisitor visit,void* context)
{
    void* raw=NULL;
    if(!xrtValueGetHandle(value,&raw,NULL,NULL) || !raw)return false;
    const xlir_io_reader* reader=raw;
    return xl6IoContextTrace(reader->origin,reader->stream,reader->contextOwner,visit,context);
}
XL6_DEFINE_NATIVE_HANDLE_POLICY(xl6IoReaderHandlePolicyV1Get,xl6_xrt_io_reader_destroy,readerTrace)
