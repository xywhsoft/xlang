#include "analysis/frontend_context.h"
#include "analysis/frontend_channel_methods.h"
#include "analysis/frontend_completion_pool.h"
#include "analysis/frozen_inputs.h"
#include "analysis/input_batch.h"
#include "analysis/report_index.h"
#include "src/compile/xl6_source_overlay.h"
#include <xrt.h>
#include <stdio.h>
#include <string.h>

static _Thread_local xls_frontend_context_scope* current;
struct xls_report_indexes** xlsFrontendReportIndexSlot(void)
{return current?&current->reportIndexes:NULL;}
void xlsFrontendReportForget(const struct XL6_SourceReport* report)
{for(xls_frontend_context_scope* scope=current;scope;scope=scope->previous)xlsReportIndexesForget(scope->reportIndexes,report);}
int xlsFrontendFrozenBind(const struct XL6_SourceOverlay* overlay,const xls_frozen_inputs* inputs)
{if(!current || !overlay || !inputs || current->frozen)return 0;current->frozen=inputs;current->frozenOverlay=overlay;return 1;}
int xlsFrontendFrozenLookup(const struct XL6_SourceOverlay* overlay,const char* path,const struct XL6_SourceOverlayItem** item)
{return current && current->frozen && current->frozenOverlay==overlay ? xlsFrozenInputsLookup(current->frozen,overlay,path,item) : 2;}
int xlsFrontendFrozenReportLookup(const struct XL6_SourceReport* report,const char* path,const struct XL6_SourceOverlayItem** item)
{return current && current->frozen && current->frozenOverlay && report && current->frozenOverlay->report==report ? xlsFrozenInputsLookup(current->frozen,current->frozenOverlay,path,item) : 2;}
typedef struct namespace_entry { xarray names; } namespace_entry;
typedef struct namespace_names {
    xmap entries,labels;
    xstrbuf display;
    size_t count,bytes,labelCount,labelBytes;
    int active,labelsReady,channelLibrary;
} namespace_names;
static void dropNamespaceEntry(xbytesview key,void* value,void* user)
{
    (void)key; (void)user; namespace_entry* entry=value;
    for(size_t i=0;i<entry->names.Count;++i) xrtFree(*(char**)xrtArrayGet(&entry->names,i));
    xrtArrayUnit(&entry->names);
}
static int fail(char* error,size_t capacity,const char* message)
{ if(error && capacity) snprintf(error,capacity,"%s",message); return 0; }
int xlsFrontendContextValid(const xls_context* context,const char* entry,char* error,size_t capacity)
{
    if(!context) return 1;
    const xls_context_spec* spec=xlsContextSpec(context);
    if(spec->nativeSelection!=XLS_NATIVE_AUTO_JIT && !xlsFrontendNativeSelectionAvailable())
        return fail(error,capacity,"selected native frontend does not support explicit package selection");
    if(spec->kind==XLS_CONTEXT_C || !xrtPathIsAbs(spec->directory) || !xrtPathIsAbs(spec->entry) ||
        !entry || strcmp(spec->entry,entry) || (spec->packagePath && strlen(spec->packagePath)>32767))
        return fail(error,capacity,"native context requires an absolute xlang entry/build directory and bounded package environment");
    if(strcmp(spec->targetKind,"exe") && strcmp(spec->targetKind,"dll") && strcmp(spec->targetKind,"shared"))
        return fail(error,capacity,"unsupported native context target kind");
    /* Members define index scope, not implicit imports. The current checker
     * must not pretend it applied C/resource/include/link build settings. */
    for(size_t i=1;i<XLS_CONTEXT_LIST_COUNT;++i) if(spec->lists[i].count)
        return fail(error,capacity,"native context build options require additional frontend support");
    return 1;
}
int xlsFrontendContextsEqual(const xls_context* a,const xls_context* b)
{ return a==b || (a && b && xlsContextEqual(a,b)); }
void xlsFrontendContextBegin(xls_frontend_context_scope* scope,const xls_context* context)
{ *scope=(xls_frontend_context_scope){.context=context,.previous=current}; current=scope; }
int xlsFrontendContextEnd(xls_frontend_context_scope* scope)
{
    if(current!=scope) return 0;
    int okay=!scope->failed && !scope->completionPool && !scope->rawBodies;
    if(scope->completionPool)xlsCompletionPoolAbort(&scope->completionPool);
    namespace_names* names=scope->namespaceNames;
    if(names) {
        if(names->active)xrtMapUnit(&names->entries);
        if(names->labelsReady)xrtMapUnit(&names->labels);
        xrtStrBufFree(&names->display);
        xrtFree(names);
    }
    xlsReportIndexesDestroy(scope->reportIndexes);scope->reportIndexes=NULL;
    scope->namespaceNames=NULL; current=scope->previous; return okay;
}
const xls_context* xlsFrontendContextCurrent(void) { return current ? current->context : NULL; }
int xlsFrontendReportDigest(const char* text,size_t size,const char* origin,unsigned char digest[32])
{
    if(size>=64u*1024u && current && current->digestInputs && !strcmp(origin,"overlay")) {
        for(size_t i=0;;++i) {
            const xls_analysis_document* doc=xlsInputBatchAt(current->digestInputs,i);
            if(!doc)break;
            const char* bytes=xlsTextData(doc->text);size_t length=xlsTextSize(doc->text);
            size_t skip=length>=3 && !memcmp(bytes,"\xef\xbb\xbf",3) ? 3 : 0;
            /* Only the actual borrowed buffer qualifies; disk, legacy and
             * synthesized sources still go through the original hash. */
            if(text!=bytes+skip || size!=length-skip)continue;
            const xls_analysis_document* old=xlsInputBatchFind(current->previousDigestInputs,doc->key);
            const xls_text* previous=old && old->identity==doc->identity && !strcmp(old->path,doc->path) ? old->text : NULL;
            return xlsTextOverlayDigest(doc->text,previous,digest);
        }
    }
    return xrtSha256(text,size,digest);
}
int xlsFrontendContextNativeSelection(void)
{ return current && current->context ? (int)xlsContextSpec(current->context)->nativeSelection : XLS_NATIVE_AUTO_JIT; }
struct xls_completion_pool_scope** xlsFrontendCompletionPoolSlot(void)
{return current ? &current->completionPool : NULL;}
struct xls_raw_scope** xlsFrontendRawBodySlot(void)
{return current ? &current->rawBodies : NULL;}
char* xlsFrontendContextPackagePath(void)
{
    const xls_context* context=xlsFrontendContextCurrent();
    if(!context) return xrtEnvGet("XLANG_PACKAGE_PATH");
    const char* value=xlsContextSpec(context)->packagePath;
    char* result=value ? xrtStrDup(value) : NULL;
    if(value && !result) current->failed|=1;
    return result;
}
char* xlsFrontendContextAbsolute(const char* path)
{
    const xls_context* context=xlsFrontendContextCurrent();
    if(!context) return xrtPathAbs(path);
    char* result=path && *path ? (xrtPathIsAbs(path) ? xrtPathAbs(path) : xrtPathJoin(xlsContextSpec(context)->directory,path)) : NULL;
    /* Windows drive-relative paths retain inherited per-drive process state.
     * Reject unresolved rooted results rather than consulting that state. */
    if(!result || !xrtPathIsAbs(result)) { xrtFree(result); current->failed|=1; return NULL; }
    return result;
}
/* Only the cursor's own public imports contribute labels. The compiler
 * still sees its resolved identities, including private imports. */
typedef struct type_label {size_t offset,length;} type_label;
static namespace_names* cursorNames(void)
{
    if(!current)return NULL;
    if(!current->namespaceNames)current->namespaceNames=xrtCalloc(1,sizeof(namespace_names));
    if(!current->namespaceNames)current->failed|=2;
    return current->namespaceNames;
}
int xlsFrontendTypeLabel(const char* internal,const char* ns,const char* name)
{
    namespace_names* names=cursorNames();
    if(!names)return 0;
    if(!names->labelsReady){
        if(!xrtMapInit(&names->labels,sizeof(type_label)))goto failed;
        names->labelsReady=1;
    }
    xbytesview key={(const unsigned char*)internal,strlen(internal)};
    if(xrtMapConstGet(&names->labels,key))return 1;
    size_t n=strlen(ns),len=strlen(name);
    if(!n || !len || !key.Size || key.Size>65536 || n>8192 || len>8192 ||
       names->labelCount>=65536 || n+len+key.Size+1>4u*1024u*1024u-names->labelBytes)return 1;
    type_label label={names->display.Size,n+1+len};
    if(!xrtStrBufAppend(&names->display,(xstrview){ns,n}) ||
       !xrtStrBufAppendByte(&names->display,'.') ||
       !xrtStrBufAppend(&names->display,(xstrview){name,len}) ||
       !xrtMapSet(&names->labels,key,&label))goto failed;
    names->labelBytes+=key.Size+label.length;
    ++names->labelCount;
    return 1;
failed:
    current->failed|=2;
    return 0;
}
static int typeNameByte(unsigned char b)
{return b>=128 || b=='_' || (b>='a' && b<='z') || (b>='A' && b<='Z') || (b>='0' && b<='9');}

/* Consume an XRT-owned bounded type string. Match whole type names, never
 * substrings of another symbol. No copy for a type with no replacements. */
char* xlsFrontendDisplayType(char* owned)
{
    namespace_names* names=current ? current->namespaceNames : NULL;
    if(!owned || !names || !names->labelCount)return owned;
    const char* pending=owned;
    xstrbuf out={0};
    for(const char* p=owned;*p;){
        if(!typeNameByte((unsigned char)*p)){++p;continue;}
        const char* start=p++;
        while(typeNameByte((unsigned char)*p))++p;
        const type_label* match=xrtMapConstGet(&names->labels,(xbytesview){(const unsigned char*)start,(size_t)(p-start)});
        if(!match)continue;
        size_t before=(size_t)(start-pending);
        if(before+match->length>8192-out.Size ||
           !xrtStrBufAppend(&out,(xstrview){pending,before}) ||
           !xrtStrBufAppend(&out,(xstrview){names->display.Data+match->offset,match->length}))goto failed;
        pending=p;
    }
    if(pending==owned)return owned;
    size_t rest=strlen(pending);
    if(rest>8192-out.Size || !xrtStrBufAppend(&out,(xstrview){pending,rest}))goto failed;
    xrtFree(owned);
    return xrtStrBufTake(&out);
failed:
    xrtStrBufFree(&out);xrtFree(owned);
    return NULL;
}

void xlsFrontendEnableChannelLibrary(void)
{
    namespace_names* names=cursorNames();
    if(names)names->channelLibrary=1;
}
int xlsFrontendChannelLibraryAvailable(void)
{
    const namespace_names* names=current ? current->namespaceNames : NULL;
    return names && names->channelLibrary;
}
int xlsFrontendNamespaceReady(void) { return current!=NULL; }
int xlsFrontendNamespaceActive(void)
{ return current && current->namespaceNames && ((namespace_names*)current->namespaceNames)->active; }
int xlsFrontendNamespaceStart(void)
{
    namespace_names* names=cursorNames();
    if(!names)return 0;
    if(names->active){current->failed|=2;return 0;}
    if(!xrtMapInit(&names->entries,sizeof(namespace_entry)) || !xrtMapSetDrop(&names->entries,dropNamespaceEntry,NULL)) {
        xrtMapUnit(&names->entries); current->failed|=2; return 0;
    }
    names->active=1; return 1;
}
int xlsFrontendNamespaceAdd(const char* internal,const char* display)
{
    if(!xlsFrontendNamespaceActive() || !internal || !display) { if(current) current->failed|=2; return 0; }
    namespace_names* names=current->namespaceNames; size_t keyBytes=strlen(internal),labelBytes=strlen(display);
    if(!keyBytes || keyBytes>65536 || !labelBytes || labelBytes>512) { current->failed|=2; return 0; }
    xbytesview key={(const unsigned char*)internal,keyBytes};
    namespace_entry* entry=xrtMapGet(&names->entries,key);
    if(entry) for(size_t i=0;i<entry->names.Count;++i)
        if(!strcmp(*(char**)xrtArrayGet(&entry->names,i),display)) return 1;
    if(names->count>=4096 || keyBytes+labelBytes+2>4u*1024u*1024u-names->bytes) { current->failed|=2; return 0; }
    char* copy=xrtStrDup(display);
    if(!copy) { current->failed|=2; return 0; }
    namespace_entry fresh={0};
    if(!entry) {
        if(!xrtArrayInit(&fresh.names,sizeof(char*))) goto failed;
        entry=&fresh;
    }
    if(!xrtArrayPush(&entry->names,&copy)) goto failed;
    if(entry==&fresh && !xrtMapSet(&names->entries,key,&fresh)) {
        dropNamespaceEntry(key,&fresh,NULL); current->failed|=2; return 0;
    }
    ++names->count; names->bytes+=keyBytes+labelBytes+2; return 1;
failed:
    xrtFree(copy); if(entry==&fresh) xrtArrayUnit(&fresh.names); current->failed|=2; return 0;
}
static const namespace_entry* namespaceEntry(const char* internal)
{
    if(!xlsFrontendNamespaceActive() || !internal) return NULL;
    const namespace_names* names=current->namespaceNames;
    return xrtMapConstGet(&names->entries,(xbytesview){(const unsigned char*)internal,strlen(internal)});
}
size_t xlsFrontendNamespaceCount(const char* internal)
{ const namespace_entry* entry=namespaceEntry(internal); return entry ? entry->names.Count : 0; }
const char* xlsFrontendNamespaceName(const char* internal,size_t index)
{
    const namespace_entry* entry=namespaceEntry(internal);
    return entry && index<entry->names.Count ? *(char* const*)xrtArrayConstGet(&entry->names,index) : NULL;
}
