#include "analysis/frontend_input_view.h"
#include <xrt.h>
#include "analysis/frontend_input_usage.h"
#include "analysis/frontend_overlay_lookup.h"
#include "analysis/input_topology.h"
#include <string.h>
static _Thread_local xls_input_usage_scope* activeUsage;
/* Private to the producing analysis. Removed before the report is consumed. */
enum { XLS_RECOGNIZED_MANIFEST = 4 };
static xls_input_usage_scope* usageForReport(const XL6_SourceReport* report)
{
    return report && activeUsage && activeUsage->bound && activeUsage->overlay->report==report ? activeUsage : NULL;
}
void xlsFrontendInputUsageBegin(xls_input_usage_scope* scope)
{if(scope){*scope=(xls_input_usage_scope){.previous=activeUsage};activeUsage=scope;}}
void xlsFrontendInputUsageBind(const struct XL6_SourceOverlay* overlay,size_t count)
{
    xlsInputTopologyBind(overlay,count);
    if(!activeUsage)return;
    /* Frozen checks use SIZE_MAX. Their report still distinguishes manifest
     * probes from accepted manifests, but has no reusable 64-bit usage mask. */
    if(activeUsage->bound || !overlay || (count>64 && count!=SIZE_MAX)){activeUsage->failed=1;return;}
    activeUsage->overlay=overlay;activeUsage->count=count;activeUsage->bound=1;
}
void xlsFrontendInputUsageRead(const struct XL6_SourceOverlay* overlay,size_t index)
{
    if(!activeUsage || !activeUsage->bound || activeUsage->overlay!=overlay)return;
    if(activeUsage->count==SIZE_MAX)return;
    if(index>=activeUsage->count){activeUsage->failed=1;return;}
    activeUsage->used|=UINT64_C(1)<<index;
}
int xlsFrontendInputUsageFailure(const struct XL6_SourceOverlay* overlay)
{
    xlsInputTopologyFailure(overlay);
    if(activeUsage && activeUsage->bound && (!overlay || activeUsage->overlay==overlay))activeUsage->failed=1;
    return 0;
}
void xlsFrontendInputUsageReportFailure(const struct XL6_SourceReport* report)
{
    xlsInputTopologyReportFailure(report);
    xls_input_usage_scope* usage=usageForReport(report);
    if(usage)usage->failed=1;
}
int xlsFrontendManifestSourceLookup(const XL6_SourceReport* report,const char* path,
                                   const XL6_SourceOverlayItem** item)
{
    const XL6_SourceOverlay* overlay=activeUsage ? activeUsage->overlay : NULL;
    if(!overlay || !overlay->count || !report || overlay->report!=report)return 0;
    size_t length=strlen(path);
    if(length<3 || path[length-3]!='.' || (path[length-2]!='x' && path[length-2]!='X') ||
       (path[length-1]!='l' && path[length-1]!='L'))return 0;
    return xlsFrontendOverlayLookup(overlay,path,item);
}
void xlsFrontendManifestRead(const XL6_SourceReport* report,const XL6_SourceReportItem* item)
{
    xls_input_usage_scope* usage=usageForReport(report);
    if(!usage)return;
    usage->manifestTracked=1;
    usage->manifestRead=(size_t)(item-report->items)+1;
}
void xlsFrontendManifestAccepted(XL6_SourceReport* report)
{
    xls_input_usage_scope* usage=usageForReport(report);
    if(!usage)return;
    if(!usage->manifestRead || usage->manifestRead>report->count){usage->failed=1;return;}
    report->items[usage->manifestRead-1].kind|=XLS_RECOGNIZED_MANIFEST;
    usage->manifestRead=0;
}
void xlsFrontendFinishInputRoles(XL6_SourceReport* report)
{
    xls_input_usage_scope* usage=usageForReport(report);
    if(!usage || !usage->manifestTracked)return;
    const int dual=XL6_SOURCE_REPORT_SOURCE|XL6_SOURCE_REPORT_MANIFEST;
    for(size_t i=0;i<report->count;++i){
        XL6_SourceReportItem* item=&report->items[i];
        if(item->kind==dual && report->complete && !usage->failed)item->kind=XL6_SOURCE_REPORT_SOURCE;
        else item->kind&=~XLS_RECOGNIZED_MANIFEST;
    }
    usage->manifestRead=0;
    usage->manifestTracked=0;
}
int xlsFrontendInputUsageEnd(xls_input_usage_scope* scope,uint64_t* used)
{
    if(used)*used=0;
    if(!scope || activeUsage!=scope)return 0;
    int complete=scope->bound && scope->count<=64 && !scope->failed;
    if(complete && used)*used=scope->used;
    activeUsage=scope->previous;return complete;
}
int xlsInputReportInputs(const XL6_SourceReport* report,xls_inputs* out)
{
    if(out) memset(out,0,sizeof(*out));
    if(!report || !out) return 0;
    *out=(xls_inputs){report->count,report->probeCount,report->packagePath,report->packagePathObserved};return 1;
}
int xlsInputReportSource(const XL6_SourceReport* report,size_t index,xls_input_source* out)
{
    if(out) memset(out,0,sizeof(*out));
    if(!report || !out || index>=report->count) return 0;
    const XL6_SourceReportItem* source=&report->items[index];
    out->path=source->path;out->text=source->text;out->origin=source->origin;
    out->size=source->size;out->rawSize=source->rawSize;out->kind=source->kind;
    memcpy(out->textSha256,source->textSha256,32);memcpy(out->rawSha256,source->rawSha256,32);return 1;
}
int xlsInputReportProbe(const XL6_SourceReport* report,size_t index,xls_input_probe* out)
{
    if(out) memset(out,0,sizeof(*out));
    if(!report || !out || index>=report->probeCount) return 0;
    *out=(xls_input_probe){report->probes[index].path,report->probes[index].exists};return 1;
}

static int reportCharge(size_t* charged,size_t amount,size_t limit)
{if(*charged>limit || amount>limit-*charged)return 0;*charged+=amount;return 1;}

int xlsInputReportCopy(const XL6_SourceReport* in,XL6_SourceReport* out,int copyText,
    size_t* charged,size_t limit,int (*cancelled)(void*),void* user)
{
    if(!in || in->count>XL6_SOURCE_REPORT_FILES || in->probeCount>65536 ||
       !reportCharge(charged,in->count*sizeof(*in->items),limit) ||
       !reportCharge(charged,in->probeCount*sizeof(*in->probes),limit))return 0;
    xl6SourceReportInit(out);
    out->items=in->count ? xrtCalloc(in->count,sizeof(*in->items)) : NULL;
    out->probes=in->probeCount ? xrtCalloc(in->probeCount,sizeof(*in->probes)) : NULL;
    if((in->count && !out->items) || (in->probeCount && !out->probes))return 0;
    out->capacity=in->count;out->probeCapacity=in->probeCount;out->probeBytes=in->probeBytes;
    out->packagePathObserved=in->packagePathObserved;
    if(in->packagePath && (!reportCharge(charged,strlen(in->packagePath)+1,limit) ||
       !(out->packagePath=xrtStrDup(in->packagePath))))return 0;
    for(size_t i=0;i<in->count;++i){
        if(cancelled && cancelled(user))return 0;
        const XL6_SourceReportItem* from=&in->items[i];XL6_SourceReportItem* to=&out->items[i];
        if(!from->path || !from->text || !from->origin || from->size>XL6_SOURCE_REPORT_FILE_BYTES ||
           from->size>XL6_SOURCE_REPORT_TOTAL_BYTES-out->bytes ||
           (strcmp(from->origin,"disk") && strcmp(from->origin,"overlay") && strcmp(from->origin,"memory")) ||
           !reportCharge(charged,strlen(from->path)+1,limit) ||
           (copyText && !reportCharge(charged,from->size+1,limit)))return 0;
        *to=*from;to->path=NULL;to->text=NULL;++out->count;
        to->path=xrtStrDup(from->path);to->text=copyText ? xrtStrDupN(from->text,from->size) : from->text;
        if(!to->path || !to->text)return 0;
        out->bytes+=to->size;
    }
    for(size_t i=0;i<in->probeCount;++i){
        if(cancelled && cancelled(user))return 0;
        const XL6_ResolutionProbe* from=&in->probes[i];XL6_ResolutionProbe* to=&out->probes[i];
        if(!from->path || !reportCharge(charged,strlen(from->path)+1,limit))return 0;
        to->exists=from->exists;to->path=xrtStrDup(from->path);++out->probeCount;if(!to->path)return 0;
    }
    return 1;
}
