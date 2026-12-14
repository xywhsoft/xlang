#ifndef XLANG_ANALYSIS_FRONTEND_TYPE_LABELS_H
#define XLANG_ANALYSIS_FRONTEND_TYPE_LABELS_H
#include <xrt.h>
#include <string.h>

/* Both a short-lived cursor query and a checked source can own this table.
 * Never interpret an import prefix or split an internal identifier to find
 * the user's namespace. Only the compiler's public export bindings qualify. */
typedef struct xls_type_labels {
    xmap labels;
    xstrbuf display;
    size_t labelCount,labelBytes;
    int labelsReady;
} xls_type_labels;
typedef struct type_label {size_t offset,length;} type_label;
static inline void xlsTypeLabelsUnit(xls_type_labels* names)
{
    if(names->labelsReady)xrtMapUnit(&names->labels);
    xrtStrBufFree(&names->display);
}
static inline int xlsTypeLabelsAdd(xls_type_labels* names,const char* internal,const char* ns,const char* name)
{
    if(!names->labelsReady){
        if(!xrtMapInit(&names->labels,sizeof(type_label)))goto failed;
        names->labelsReady=1;
    }
    xbytesview key={(const unsigned char*)internal,strlen(internal)};
    if(xrtMapConstGet(&names->labels,key))return 1;
    size_t n=strlen(ns),len=strlen(name);
    if(!len || !key.Size || key.Size>65536 || n>8192 || len>8192 ||
       names->labelCount>=65536 || n+len+key.Size+1>4u*1024u*1024u-names->labelBytes)return 1;
    type_label label={names->display.Size,n+(n!=0)+len};
    if((n && (!xrtStrBufAppend(&names->display,(xstrview){ns,n}) ||
              !xrtStrBufAppendByte(&names->display,'.'))) ||
       !xrtStrBufAppend(&names->display,(xstrview){name,len}) ||
       !xrtMapSet(&names->labels,key,&label))goto failed;
    names->labelBytes+=key.Size+label.length;
    ++names->labelCount;
    return 1;
failed:
    return 0;
}
static inline int xlsTypeNameByte(unsigned char b)
{return b>=128 || b=='_' || (b>='a' && b<='z') || (b>='A' && b<='Z') || (b>='0' && b<='9');}

static inline int xlsTypeHasInternalName(const char* type)
{
    for(const char* p=type;*p;){
        if(!xlsTypeNameByte((unsigned char)*p)){++p;continue;}
        if(!strncmp(p,"__xl6_import_",13))return 1;
        while(xlsTypeNameByte((unsigned char)*p))++p;
    }
    return 0;
}

/* Consume an XRT-owned bounded type string. Match whole type names, never
 * substrings of another symbol. No copy for a type with no replacements. */
static inline char* xlsTypeLabelsApply(const xls_type_labels* names,char* owned)
{
    if(!owned || !names || !names->labelCount)return owned;
    const char* pending=owned;
    xstrbuf out={0};
    for(const char* p=owned;*p;){
        if(!xlsTypeNameByte((unsigned char)*p)){++p;continue;}
        const char* start=p++;
        while(xlsTypeNameByte((unsigned char)*p))++p;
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

#endif
