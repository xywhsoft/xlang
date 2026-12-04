#include "xl6_io_private.inc"

static bool writerTrace(const xvalue* value,xrtownershipvisitor visit,void* context)
{
    void* raw=NULL;
    if(!xrtValueGetHandle(value,&raw,NULL,NULL) || !raw)return false;
    const xlir_io_writer* writer=raw;
    return xl6IoContextTrace(writer->origin,writer->stream,writer->contextOwner,visit,context);
}
XL6_DEFINE_NATIVE_HANDLE_POLICY(xl6IoWriterHandlePolicyV1Get,xl6_xrt_io_writer_destroy,writerTrace)
