#include "analysis/frontend_overlay.h"
#include <xrt.h>
#include <string.h>

int xlsFrontendOverlayBorrow(XL6_SourceOverlay* overlay,const xls_input_batch* batch,
    int (*cancelled)(void*),void* user)
{
    if(!overlay || !batch || overlay->count || overlay->bytes)return 0;
    xls_semantic_input inputs[64];size_t count=xlsInputBatchInputs(batch,inputs,64);
    for(size_t i=0;i<count;++i) {
        if(cancelled && cancelled(user))return -1;
        const xls_semantic_input* in=&inputs[i];size_t bom=0;
        const XL6_SourceOverlayItem* duplicate=NULL;
        /* Match original absolute-path/duplicate/byte limits. Text is a
         * retained xls_text: strict UTF-8, no embedded NUL, trailing NUL.
         * Public raw-input constructors still use the original copying Set. */
        if(!in->path || !xrtPathIsAbs(in->path) || !in->text ||
           in->size>XL6_SOURCE_OVERLAY_BYTES || xlsFrontendOverlayLookup(overlay,in->path,&duplicate)!=0)return 0;
        if(in->size>=3 && !memcmp(in->text,"\xef\xbb\xbf",3))bom=3;
        size_t size=in->size-bom;
        if(size>XL6_SOURCE_OVERLAY_TOTAL-overlay->bytes)return 0;
        char* path=xrtPathAbs(in->path);if(!path)return 0;
        overlay->items[overlay->count++]=(XL6_SourceOverlayItem){path,(char*)in->text+bom,size};
        overlay->bytes+=size;
    }
    return 1;
}
xls_text* xlsFrontendOverlayRetainMatchingText(const xls_frontend_overlay_views* views,
    const char* path,const char* text,size_t size)
{
    if(!views || !views->overlay || !views->batch || !path || !text) return NULL;
    const XL6_SourceOverlay* overlay=views->overlay;
    for(size_t i=0;i<overlay->count;++i) {
        const XL6_SourceOverlayItem* item=&overlay->items[i];
        if(item->size!=size || strcmp(item->path,path)) continue;
        /* Borrow installs items in batch order. Verify this item's exact
         * buffer before treating its editor index as a report-byte index. */
        const xls_analysis_document* doc=xlsInputBatchAt(views->batch,i);
        if(!doc || xlsTextSize(doc->text)!=size || xlsTextData(doc->text)!=item->text ||
           memcmp(item->text,text,size)) return NULL;
        return xlsTextRetain(doc->text);
    }
    return NULL;
}
void xlsFrontendOverlayClear(XL6_SourceOverlay* overlay,const xls_input_batch* owner)
{
    if(owner && overlay)for(size_t i=0;i<overlay->count;++i)overlay->items[i].text=NULL;
    xl6SourceOverlayClear(overlay);
}
