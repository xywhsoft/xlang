#ifndef XL6_FOREIGN_DECL_H
#define XL6_FOREIGN_DECL_H

#include "src/ast/xl6_ast.h"
#include "src/type/xl6_foreign_call_contract.h"
#include <string.h>

/* Declaration facts only. Backends consume the corresponding closed XLIR
 * contract, never these AST nodes. A caller lifetime is explicit: this view
 * does not retain, destroy, or extend the lifetime of its C object. */
typedef struct XL6_ForeignClassDecl {
    char cName[64];
    char header[256];
    XL6_ForeignLifetimeAbi lifetime;
    char policy[64],scope[64],watch[64],domain[64],owner[256];
    uint32 ownerSymbol;
    bool recordProjection;
} XL6_ForeignClassDecl;

static inline const XL6_AstNode* xl6ForeignFunctionAttributes(const XL6_AstNode* node)
{
    if (!node || !node->childCount) return NULL;
    const XL6_AstNode* last = node->children[node->childCount - 1];
    return last && last->kind == XL6_AST_FIELD_ATTR && last->text &&
        !strcmp(last->text, "c_call") ? last : NULL;
}

static inline int xl6ForeignDecimalInt(const XL6_AstNode* node, int32* output)
{
    int negative = node && node->kind == XL6_AST_UNARY && node->text &&
        !strcmp(node->text, "-") && node->childCount == 1;
    if (negative) node = node->children[0];
    if (!node || node->kind != XL6_AST_INT || !node->text || !*node->text) return 0;
    uint64 value = 0, limit = negative ? UINT64_C(2147483648) : INT32_MAX;
    for (const unsigned char* p = (const unsigned char*)node->text; *p; ++p) {
        if (*p < '0' || *p > '9' || value > (limit - (*p - '0')) / 10u) return 0;
        value = value * 10u + (*p - '0');
    }
    *output = negative ? (int32)(-(int64)value) : (int32)value;
    return 1;
}

static inline int xl6ForeignQuotedText(const XL6_AstNode*,char*,size_t);
static inline int xl6ForeignIdentifier(const char*);
static inline int xl6ForeignPointerSpelling(const char*);
static inline int xl6ForeignHeaderName(const char*);
#include "src/type/xl6_foreign_region_decl.h"
#include "src/type/xl6_foreign_native_sequence_decl.h"
#include "src/type/xl6_foreign_owned_output_decl.h"
static inline int xl6ForeignFunctionHeaderRead(const XL6_AstNode* attr,char* output,size_t capacity)
{
    return attr && attr->text && !strcmp(attr->text,"header") && attr->childCount==1 &&
        xl6ForeignQuotedText(attr->children[0],output,capacity) && xl6ForeignHeaderName(output);
}

static inline int xl6ForeignPointerQualifierRead(const XL6_AstNode* attr,uint32* parameter)
{
    int32 index;
    if(!attr || !attr->text || strcmp(attr->text,"c_const") || attr->childCount!=1 ||
        !xl6ForeignDecimalInt(attr->children[0],&index) || index<0 || index>=64)return 0;
    if(parameter)*parameter=(uint32)index;
    return 1;
}
static inline int xl6ForeignDataSnapshotRead(const XL6_AstNode* attr,uint32* parameter)
{
    int32 index;
    if(!attr || !attr->text || strcmp(attr->text,"c_data_snapshot") || attr->childCount!=1 ||
        !xl6ForeignDecimalInt(attr->children[0],&index) || index<0 || index>=64)return 0;
    if(parameter)*parameter=(uint32)index;
    return 1;
}
static inline int xl6ForeignDataSnapshotParameter(const XL6_AstNode* node,size_t parameter)
{
    const XL6_AstNode* attrs=xl6ForeignFunctionAttributes(node);
    for(size_t i=0;attrs && i<attrs->childCount;++i){uint32 p;
        if(xl6ForeignDataSnapshotRead(attrs->children[i],&p) && p==parameter)return 1;
    }
    return 0;
}
static inline int xl6ForeignResultDataSnapshotRead(const XL6_AstNode* attr,uint32* ordinal)
{
    int32 index;
    if(!attr || !attr->text || strcmp(attr->text,"c_data_snapshot_result") || attr->childCount!=1 ||
        !xl6ForeignDecimalInt(attr->children[0],&index) || index<0 || index>=64)return 0;
    if(ordinal)*ordinal=(uint32)index;
    return 1;
}
static inline int xl6ForeignOutputSizeRead(const XL6_AstNode* attr,XL6_ForeignOutputSizeContract* output)
{
    int32 index;XL6_ForeignOutputSizeContract row={0};
    if(!attr || !attr->text || strcmp(attr->text,"c_output_size") || attr->childCount!=2 ||
        !xl6ForeignDecimalInt(attr->children[0],&index) || index<0 || index>=64 ||
        !xl6ForeignQuotedText(attr->children[1],row.field,sizeof(row.field)) || !xl6ForeignIdentifier(row.field))return 0;
    row.physicalIndex=(uint32)index;if(output)*output=row;return 1;
}
static inline int xl6ForeignOutputViewRead(const XL6_AstNode* attr,XL6_ForeignOutputViewContract* output)
{
    int32 index;char kind[16];XL6_ForeignOutputViewContract row={0};
    if(!attr || !attr->text)return 0;
    if(!strcmp(attr->text,"c_output_retain")){
        char success[32];
        if(attr->childCount!=4 || !xl6ForeignDecimalInt(attr->children[0],&index) || index<0 || index>=64 ||
            !attr->children[1] || attr->children[1]->kind!=XL6_AST_NAME || !attr->children[1]->text ||
            !xl6ForeignQuotedText(attr->children[2],success,sizeof(success)) ||
            !attr->children[3] || attr->children[3]->kind!=XL6_AST_NAME || !attr->children[3]->text)return 0;
        row.retainSuccess=!strcmp(success,"zero") ? XL6_FOREIGN_RETAIN_ZERO :
            !strcmp(success,"positive") ? XL6_FOREIGN_RETAIN_POSITIVE:0;
        if(!row.retainSuccess)return 0;
        row.physicalIndex=(uint32)index;row.conversion=XL6_FOREIGN_OUTPUT_CONVERSION_RETAINED_NATIVE;
        row.retainSymbol=attr->children[1]->semanticSymbolId;row.rollbackSymbol=attr->children[3]->semanticSymbolId;
        if(output)*output=row;
        return 1;
    }
    if(strcmp(attr->text,"c_output_view") || attr->childCount!=2 ||
        !xl6ForeignDecimalInt(attr->children[0],&index) || index<0 || index>=64 ||
        !xl6ForeignQuotedText(attr->children[1],kind,sizeof(kind)))return 0;
    row.conversion=!strcmp(kind,"text") ? XL6_FOREIGN_OUTPUT_CONVERSION_TEXT :
        !strcmp(kind,"bytes") ? XL6_FOREIGN_OUTPUT_CONVERSION_BYTES :
        !strcmp(kind,"cstring") ? XL6_FOREIGN_OUTPUT_CONVERSION_CSTRING :
        !strcmp(kind,"owned_value") ? XL6_FOREIGN_OUTPUT_CONVERSION_OWNED_VALUE : XL6_FOREIGN_OUTPUT_CONVERSION_INVALID;
    if(!row.conversion)return 0;
    row.physicalIndex=(uint32)index;if(output)*output=row;return 1;
}
/* Closed member paths contain identifiers only, with bounded nesting. */
static inline int xl6ForeignPackPath(const char* path)
{
    if(!path || !*path)return 0;
    size_t depth=0;const char* part=path;
    for(const char* p=path;;++p)if(*p=='.' || !*p){
        size_t length=(size_t)(p-part);char name[64];
        if(!length || length>=sizeof(name) || ++depth>8)return 0;
        memcpy(name,part,length);name[length]=0;if(!xl6ForeignIdentifier(name))return 0;
        if(!*p)return 1;
        part=p+1;
    }
}
static inline int xl6ForeignPackPathsOverlap(const char* a,const char* b)
{size_t na=strlen(a),nb=strlen(b);return !strcmp(a,b) || (na<nb && !strncmp(a,b,na) && b[na]=='.') || (nb<na && !strncmp(a,b,nb) && a[nb]=='.');}
#include "src/type/xl6_foreign_output_record_decl.h"
static inline int xl6ForeignConstPointerName(const char* input,char* output,size_t capacity)
{
    if(!input || !output || !capacity || !strncmp(input,"const ",6) ||
        !strchr(input,'*') || !xl6ForeignPointerSpelling(input) ||
        strlen(input)+7>capacity)return 0;
    memcpy(output,"const ",6);memcpy(output+6,input,strlen(input)+1);return 1;
}

static inline int xl6ForeignCallbackSpanElementType(const char* pointer,char* type,size_t capacity)
{
    return xl6ForeignCallbackSpanPointeeName(pointer,type,capacity) && xl6ForeignIdentifier(type);
}

static inline int xl6ForeignCallbackOwnedOutputElement(const char* name, char* element, size_t capacity)
{
    return xl6ForeignOwnedOutputPointeeName(name, element, capacity) && xl6ForeignIdentifier(element);
}

static inline bool xl6ForeignCallbackProjectionAttribute(const XL6_AstNode* attr)
{
    return attr && attr->text && (!strcmp(attr->text,"c_callback_span") ||
        !strcmp(attr->text,"c_callback_owned_output") || !strcmp(attr->text,"c_callback_region"));
}

static inline int xl6ForeignCallbackRegionExtentRead(const XL6_AstNode* node,XL6_ForeignCallbackRegionExtent* extent)
{
    char selector[80];
    if(!xl6ForeignQuotedText(node,selector,sizeof(selector)))return 0;
    const char* cursor=selector;
    if(!strncmp(cursor,"observer.",9)){
        cursor+=9;
        if(!xl6ForeignIdentifier(cursor) || strlen(cursor)>=sizeof(extent->field))return 0;
        extent->argument=XL6_FOREIGN_CALLBACK_REGION_OBSERVED;
        memcpy(extent->field,cursor,strlen(cursor)+1);
        return 1;
    }
    if(*cursor<'0' || *cursor>'9')return 0;
    uint32 index=0;
    while(*cursor>='0' && *cursor<='9'){
        index=index*10u+(uint32)(*cursor++-'0');
        if(index>=64)return 0;
    }
    extent->argument=index;
    if(!*cursor)return 1;
    if(*cursor++!='.' || !xl6ForeignIdentifier(cursor) || strlen(cursor)>=sizeof(extent->field))return 0;
    memcpy(extent->field,cursor,strlen(cursor)+1);
    return 1;
}

static inline int xl6ForeignCallbackRegionExtentValid(const XL6_ForeignCallbackRegionExtent* extent,uint32 projected,bool observed)
{
    return (observed ? extent->argument==XL6_FOREIGN_CALLBACK_REGION_OBSERVED && extent->field[0]:
        extent->argument<64 && extent->argument!=projected) &&
        memchr(extent->field,0,sizeof(extent->field)) &&
        (!extent->field[0] || xl6ForeignIdentifier(extent->field));
}

static inline int xl6ForeignCallbackRegionObserverValid(const XL6_ForeignCallbackSpanContract* row)
{
    const XL6_ForeignCallbackRegionObserver* observer=&row->regionObserver;
    if(observer->function[0]){
        return !row->regionNullable && memchr(observer->function,0,sizeof(observer->function)) &&
            memchr(observer->record,0,sizeof(observer->record)) &&
            xl6ForeignIdentifier(observer->function) && xl6ForeignIdentifier(observer->record) &&
            observer->inputs[0]<64 && observer->inputs[1]<64 && observer->inputs[0]!=observer->inputs[1] &&
            observer->inputs[0]!=row->argument && observer->inputs[1]!=row->argument;
    }
    const XL6_ForeignCallbackRegionObserver empty={0};
    return !memcmp(observer,&empty,sizeof(empty));
}

static inline int xl6ForeignCallbackSpanContractValid(const XL6_ForeignCallbackSpanContract* row)
{
    if(xl6ForeignCallbackRegion(row)){
        const bool observed=row->regionObserver.function[0]!=0;
        return !row->rollbackCName[0] && !row->fixedCount && !row->countsElements &&
            row->countAbi==XL6_FOREIGN_SPAN_COUNT_INT && row->regionUnitBytes<=INT32_MAX &&
            row->regionNullable<=1 && (!row->regionNullable || !xl6ForeignCallbackSpanWritable(row)) &&
            xl6ForeignCallbackSpanPointerValid(row->pointerCName) &&
            xl6ForeignCallbackRegionObserverValid(row) &&
            xl6ForeignCallbackRegionExtentValid(&row->regionWidth,row->argument,observed) &&
            xl6ForeignCallbackRegionExtentValid(&row->regionHeight,row->argument,observed);
    }
    const XL6_ForeignCallbackRegionExtent empty={0};
    if(row->regionNullable || row->regionObserver.function[0] || !xl6ForeignCallbackRegionObserverValid(row) ||
        memcmp(&row->regionWidth,&empty,sizeof(empty)) ||
        memcmp(&row->regionHeight,&empty,sizeof(empty)))return 0;
    if(xl6ForeignCallbackOwnedOutput(row))
        return !row->countAbi && !row->fixedCount && !row->countsElements && !row->pointerCName[0] &&
            xl6ForeignIdentifier(row->rollbackCName);
    if(row->fixedCount){
        if(row->countAbi || row->fixedCount>INT32_MAX || row->countsElements!=1)return 0;
    }else if(row->countAbi!=XL6_FOREIGN_SPAN_COUNT_INT && row->countAbi!=XL6_FOREIGN_SPAN_COUNT_SIZE)
        return 0;
    char item[128];
    return row->countsElements==1 ? xl6ForeignCallbackSpanElementType(row->pointerCName,item,sizeof(item)) :
        !row->countsElements && xl6ForeignCallbackSpanPointerValid(row->pointerCName);
}

static inline int xl6ForeignCallbackSpanRead(const XL6_AstNode* attr,XL6_ForeignCallbackSpanContract* output)
{
    XL6_ForeignCallbackSpanContract row={0};int32 parameter,argument;char count[32];
    if(!xl6ForeignCallbackProjectionAttribute(attr) || attr->childCount<3 ||
        !xl6ForeignDecimalInt(attr->children[0],&parameter) || parameter<0 || parameter>=XL6_FOREIGN_PACK_LOGICAL_LIMIT ||
        !xl6ForeignDecimalInt(attr->children[1],&argument) || argument<0 || argument>=64)return 0;
    if(!strcmp(attr->text,"c_callback_region")){
        int32 unit;
        if((attr->childCount!=6 && attr->childCount!=7 && attr->childCount!=10) ||
            !xl6ForeignQuotedText(attr->children[2],row.pointerCName,sizeof(row.pointerCName)) ||
            !xl6ForeignCallbackRegionExtentRead(attr->children[3],&row.regionWidth) ||
            !xl6ForeignCallbackRegionExtentRead(attr->children[4],&row.regionHeight) ||
            !xl6ForeignDecimalInt(attr->children[5],&unit) || unit<=0)return 0;
        row.regionUnitBytes=(uint32)unit;
        row.countAbi=XL6_FOREIGN_SPAN_COUNT_INT;
        if(attr->childCount==7){
            if(!xl6ForeignQuotedText(attr->children[6],count,sizeof(count)) || strcmp(count,"nullable"))return 0;
            row.regionNullable=1;
        }
        if(attr->childCount==10){
            int32 first,second;
            if(!xl6ForeignQuotedText(attr->children[6],row.regionObserver.function,sizeof(row.regionObserver.function)) ||
                !row.regionObserver.function[0] ||
                !xl6ForeignQuotedText(attr->children[7],row.regionObserver.record,sizeof(row.regionObserver.record)) ||
                !xl6ForeignDecimalInt(attr->children[8],&first) || first<0 || first>=64 ||
                !xl6ForeignDecimalInt(attr->children[9],&second) || second<0 || second>=64)return 0;
            row.regionObserver.inputs[0]=(uint32)first;
            row.regionObserver.inputs[1]=(uint32)second;
        }
    }else if(!strcmp(attr->text,"c_callback_owned_output")){
        if(attr->childCount!=3 || !xl6ForeignQuotedText(attr->children[2],row.rollbackCName,sizeof(row.rollbackCName)) ||
            !row.rollbackCName[0])return 0;
    }else if(attr->childCount<4 || attr->childCount>5 || !xl6ForeignQuotedText(attr->children[2],row.pointerCName,sizeof(row.pointerCName)) ||
        !xl6ForeignQuotedText(attr->children[3],count,sizeof(count)))return 0;
    else if(!strcmp(count,"fixed")){
        int32 fixedCount;
        if(attr->childCount!=5 || !xl6ForeignDecimalInt(attr->children[4],&fixedCount) || fixedCount<=0)return 0;
        row.fixedCount=(uint32)fixedCount;
        row.countsElements=1;
    }else{
        if(!strcmp(count,"int"))row.countAbi=XL6_FOREIGN_SPAN_COUNT_INT;
        else if(!strcmp(count,"size_t"))row.countAbi=XL6_FOREIGN_SPAN_COUNT_SIZE;
        else return 0;
        if(attr->childCount==5){
            if(!xl6ForeignQuotedText(attr->children[4],count,sizeof(count)) || strcmp(count,"elements"))return 0;
            row.countsElements=1;
        }
    }
    row.parameter=(uint32)parameter;row.argument=(uint32)argument;
    if(!xl6ForeignCallbackSpanContractValid(&row))return 0;
    if(output)*output=row;
    return 1;
}

static inline int xl6ForeignRetainRead(const XL6_AstNode* attr,XL6_ForeignRetainContract* output)
{
    XL6_ForeignRetainContract row={0};char success[32];
    if(!attr || !attr->text || strcmp(attr->text,"c_retain") || attr->childCount!=3 ||
        !attr->children[0] || attr->children[0]->kind!=XL6_AST_NAME || !attr->children[0]->text ||
        !xl6ForeignQuotedText(attr->children[1],success,sizeof(success)) ||
        !attr->children[2] || attr->children[2]->kind!=XL6_AST_NAME || !attr->children[2]->text)return 0;
    if(!strcmp(success,"zero"))row.success=XL6_FOREIGN_RETAIN_ZERO;
    else if(!strcmp(success,"positive"))row.success=XL6_FOREIGN_RETAIN_POSITIVE;
    else return 0;
    row.retainSymbol=attr->children[0]->semanticSymbolId;
    row.rollbackSymbol=attr->children[2]->semanticSymbolId;
    if(output)*output=row;
    return 1;
}

static inline int xl6ForeignStorageRead(const XL6_AstNode* attr,XL6_ForeignStorageContract* output)
{
    XL6_ForeignStorageContract row={0};
    if(!attr || !attr->text || strcmp(attr->text,"c_inplace") || (attr->childCount!=1 && attr->childCount!=3) ||
        !xl6ForeignQuotedText(attr->children[0],row.recordCName,sizeof(row.recordCName)) ||
        !xl6ForeignIdentifier(!strncmp(row.recordCName,"struct ",7) ? row.recordCName+7 : row.recordCName))return 0;
    if(attr->childCount==1){row.kind=XL6_FOREIGN_STORAGE_POLICY;if(output)*output=row;return 1;}
    if(
        !attr->children[1] || attr->children[1]->kind!=XL6_AST_NAME || !attr->children[1]->text ||
        !xl6ForeignDecimalInt(attr->children[2],&row.successCode))return 0;
    row.kind=XL6_FOREIGN_STORAGE_NATIVE_ADOPTION;
    row.adoptSymbol=attr->children[1]->semanticSymbolId;
    if(output)*output=row;
    return 1;
}

static inline int xl6ForeignFieldLengthRead(const XL6_AstNode* attr,XL6_ForeignFieldLengthContract* output)
{
    XL6_ForeignFieldLengthContract row={0};char count[32];
    if(!attr || !attr->text || strcmp(attr->text,"c_length") || attr->childCount<2 || attr->childCount>3 ||
        !xl6ForeignQuotedText(attr->children[0],row.field,sizeof(row.field)) || !xl6ForeignIdentifier(row.field) ||
        !xl6ForeignQuotedText(attr->children[1],count,sizeof(count)))return 0;
    if(!strcmp(count,"int"))row.countAbi=XL6_FOREIGN_SPAN_COUNT_INT;
    else if(!strcmp(count,"size_t"))row.countAbi=XL6_FOREIGN_SPAN_COUNT_SIZE;
    else return 0;
    if(attr->childCount==3){
        if(row.countAbi!=XL6_FOREIGN_SPAN_COUNT_INT ||
            !xl6ForeignQuotedText(attr->children[2],count,sizeof(count)) || strcmp(count,"minus_one_terminated"))return 0;
        row.countAbi=XL6_FOREIGN_FIELD_COUNT_INT_OR_CSTRING;
    }
    if(output)*output=row;
    return 1;
}

static inline int xl6ForeignValueRead(const XL6_AstNode* attr,XL6_ForeignValueContract* output)
{
    XL6_ForeignValueContract row={0};int32 p;
    if(!attr || !attr->text || strcmp(attr->text,"c_value") || attr->childCount!=2 ||
        !xl6ForeignDecimalInt(attr->children[0],&p) || p<0 || p>=64 ||
        !xl6ForeignQuotedText(attr->children[1],row.cName,sizeof(row.cName)) ||
        !xl6ForeignIdentifier(!strncmp(row.cName,"struct ",7) ? row.cName+7 : row.cName))return 0;
    row.parameter=(uint32)p;if(output)*output=row;return 1;
}

static inline int xl6ForeignParameterRead(const XL6_AstNode* attr,
    XL6_ForeignParameterContract* output)
{
    XL6_ForeignParameterContract result={0};
    int32 index;
    if(!attr || !attr->text || !attr->childCount ||
        !xl6ForeignDecimalInt(attr->children[0],&index) || index<0 || index>=XL6_FOREIGN_PACK_LOGICAL_LIMIT ||
        (index>=64 && strcmp(attr->text,"c_owned_callback")))return 0;
    result.parameter=(uint32)index;
    if(!strcmp(attr->text,"c_span")) {
        char count[32];
        if((attr->childCount<3 || attr->childCount>5) || !xl6ForeignQuotedText(attr->children[1],result.pointerCName,sizeof(result.pointerCName)) ||
            !xl6ForeignPointerSpelling(result.pointerCName) ||
            !xl6ForeignQuotedText(attr->children[2],count,sizeof(count)))return 0;
        size_t headerIndex=3;
        if(attr->childCount>=4 && attr->children[3] && attr->children[3]->kind!=XL6_AST_STRING){
            int32 limit;
            if(!xl6ForeignDecimalInt(attr->children[3],&limit) || limit<0 || limit==index || limit>=64)return 0;
            result.spanLimitIndexPlusOne=(uint32)limit+1;headerIndex=4;
        }
        if(attr->childCount>headerIndex && (!xl6ForeignQuotedText(attr->children[headerIndex],result.header,sizeof(result.header)) ||
            !xl6ForeignHeaderName(result.header)))return 0;
        if(attr->childCount>headerIndex+1)return 0;
        result.kind=XL6_FOREIGN_PARAMETER_SPAN;
        if(!strcmp(count,"size_t"))result.countAbi=XL6_FOREIGN_SPAN_COUNT_SIZE;
        else if(!strcmp(count,"int"))result.countAbi=XL6_FOREIGN_SPAN_COUNT_INT;
        else if(!strcmp(count,"uint64_t"))result.countAbi=XL6_FOREIGN_SPAN_COUNT_U64;
        else return 0;
        const char* element=result.pointerCName;
        if(!strncmp(element,"const ",6)){result.readOnly=true;element+=6;}
        const char* end=strchr(element,'*');
        if(!end || end[1])return 0; /* Exactly one explicit pointer level. */
        size_t bytes=(size_t)(end-element);
        while(bytes && element[bytes-1]==' ')--bytes;
        if(!bytes || bytes>=sizeof(result.elementCName))return 0;
        memcpy(result.elementCName,element,bytes);result.elementCName[bytes]=0;
        if(result.spanLimitIndexPlusOne && (!result.readOnly ||
            (strcmp(result.elementCName,"void") && strcmp(result.elementCName,"char") &&
             strcmp(result.elementCName,"unsigned char") && strcmp(result.elementCName,"uint8_t"))))return 0;
    } else if(!strcmp(attr->text,"c_owned_callback")) {
        int32 owner;
        if((attr->childCount<4 || attr->childCount>6) ||
            !xl6ForeignDecimalInt(attr->children[1],&owner) || owner < -1 || owner>=64 ||
            !xl6ForeignQuotedText(attr->children[2],result.callbackOwnerCName,sizeof(result.callbackOwnerCName)) ||
            !xl6ForeignIdentifier(result.callbackOwnerCName) ||
            !xl6ForeignDecimalInt(attr->children[3],&result.callbackFailureCode))return 0;
        result.kind=XL6_FOREIGN_PARAMETER_RETAINED_CALLBACK;
        result.callbackOwnerIndexPlusOne=(uint32)(owner+1);
        if(attr->childCount>=5) {
            char order[16];
            if(!xl6ForeignQuotedText(attr->children[4],order,sizeof(order)))return 0;
            if(!strcmp(order,"first"))result.callbackUserMode=XL6_FOREIGN_CALLBACK_USER_FIRST;
            else if(!strcmp(order,"receiver"))result.callbackUserMode=XL6_FOREIGN_CALLBACK_USER_RECEIVER;
            else if(!strcmp(order,"owned_text") && attr->childCount==5)result.callbackResultKind=XL6_FOREIGN_CALLBACK_RESULT_OWNED_TEXT;
            else if(strcmp(order,"last"))return 0;
        }
        if(attr->childCount==6){
            char kind[32];
            if(!xl6ForeignQuotedText(attr->children[5],kind,sizeof(kind)) || strcmp(kind,"owned_text"))return 0;
            result.callbackResultKind=XL6_FOREIGN_CALLBACK_RESULT_OWNED_TEXT;
        }
    } else if(!strcmp(attr->text,"c_sync_callback")) {
        int32 owner;
        if((attr->childCount<3 || attr->childCount>5) ||
            !xl6ForeignDecimalInt(attr->children[1],&owner) || owner < -1 || owner>=64 ||
            !xl6ForeignDecimalInt(attr->children[2],&result.callbackFailureCode))return 0;
        result.kind=XL6_FOREIGN_PARAMETER_SYNC_CALLBACK;
        result.callbackOwnerIndexPlusOne=(uint32)(owner+1);
        if(attr->childCount>=4){
            char order[16];
            if(!xl6ForeignQuotedText(attr->children[3],order,sizeof(order)))return 0;
            if(!strcmp(order,"first"))result.callbackUserMode=XL6_FOREIGN_CALLBACK_USER_FIRST;
            else if(strcmp(order,"last"))return 0;
        }
        if(attr->childCount==5 && (!xl6ForeignQuotedText(attr->children[4],result.header,sizeof(result.header)) ||
            !xl6ForeignHeaderName(result.header)))return 0;
    } else return 0;
    if(output)*output=result;
    return 1;
}

/* Explicit language limit parameters have no independent physical C slot.
 * Several spans may share one limit, each clamped to its own byte length. */
static inline uint64 xl6ForeignSpanLimitParameters(const XL6_AstNode* node)
{
    uint64 mask=0;const XL6_AstNode* attrs=xl6ForeignFunctionAttributes(node);
    for(size_t i=0;attrs && i<attrs->childCount;++i){
        XL6_ForeignParameterContract row;
        if(xl6ForeignParameterRead(attrs->children[i],&row) && row.spanLimitIndexPlusOne)
            mask|=UINT64_C(1)<<(row.spanLimitIndexPlusOne-1);
    }
    return mask;
}

/* No output may split a pointer/count or callback/userdata/owner group. */
static inline int xl6ForeignMultiOutputRead(const XL6_AstNode* attr,uint32 slots[64],size_t* count)
{
    if(!attr || !attr->text || strcmp(attr->text,"c_outputs") || attr->childCount<2 || attr->childCount>64)return 0;
    for(size_t i=0;i<attr->childCount;++i){
        int32 slot;
        if(!xl6ForeignDecimalInt(attr->children[i],&slot))return 0;
        if(!i && slot==-1){slots[i]=UINT32_MAX;continue;}
        if(slot<0 || slot>=64 || (i && slots[i-1]!=UINT32_MAX && (uint32)slot<=slots[i-1]))return 0;
        slots[i]=(uint32)slot;
    }
    *count=attr->childCount;return 1;
}
static inline int xl6ForeignMultiOutputSlotsValid(const XL6_ForeignCallFacts* f,size_t inputs,size_t receiver,const uint32* slots,size_t outputs)
{
    if(xl6ForeignValueOutputHasReturn(f->valueOutput)){
        if(outputs<2 || slots[0]!=UINT32_MAX)return 0;
        ++slots;--outputs;
    }else if(outputs && slots[0]==UINT32_MAX)return 0;
    size_t physical=0,p=0,o=0;
    while(p<inputs || o<outputs){
        if(o<outputs && slots[o]==physical){++o;++physical;continue;}
        if(p>=inputs || (o<outputs && slots[o]<physical))return 0;
        size_t explicitParameter=p>=receiver ? p-receiver : SIZE_MAX;
        physical+=explicitParameter<64 && (f->physicalPairs&(UINT64_C(1)<<explicitParameter)) ? 2 :
            explicitParameter<64 && (f->retainedCallbacks&(UINT64_C(1)<<explicitParameter)) ? 3 : 1;
        ++p;
    }
    return 1;
}
#include "src/type/xl6_foreign_array_decl.h"
#include "src/type/xl6_foreign_pack_decl.h"

static inline int xl6ForeignFieldCallName(const XL6_AstNode* node,char* field,size_t capacity)
{
    XL6_AstNode name={0};name.kind=XL6_AST_STRING;name.text=node ? node->text:NULL;
    return xl6ForeignQuotedText(&name,field,capacity) && xl6ForeignIdentifier(field);
}
static inline int xl6ForeignFieldCallReceiverValid(const XL6_ForeignFieldCallContract* row)
{
    if(!row || !memchr(row->receiverField,0,sizeof(row->receiverField)) ||
        !memchr(row->receiverCName,0,sizeof(row->receiverCName)))return 0;
    if(!row->receiverField[0])return !row->receiverCName[0];
    return xl6ForeignIdentifier(row->receiverField) && strchr(row->receiverCName,'*') &&
        xl6ForeignPointerSpelling(row->receiverCName);
}
static inline int xl6ForeignFieldCallRead(const XL6_AstNode* node,const XL6_AstNode* attr,
    XL6_ForeignFieldCallContract* output)
{
    XL6_ForeignFieldCallContract row={0};
    if(!attr || !attr->text || strcmp(attr->text,"c_field_call") ||
        !xl6ForeignFieldCallName(node,row.field,sizeof(row.field)))return 0;
    if(attr->childCount && (attr->childCount!=2 ||
        !xl6ForeignQuotedText(attr->children[0],row.receiverField,sizeof(row.receiverField)) ||
        !row.receiverField[0] ||
        !xl6ForeignQuotedText(attr->children[1],row.receiverCName,sizeof(row.receiverCName))))return 0;
    if(!xl6ForeignFieldCallReceiverValid(&row))return 0;
    if(output)*output=row;
    return 1;
}
static inline int xl6ForeignFunctionFieldCall(const XL6_AstNode* node)
{
    const XL6_AstNode* attrs=xl6ForeignFunctionAttributes(node);
    for(size_t i=0;attrs && i<attrs->childCount;++i)
        if(attrs->children[i] && attrs->children[i]->text && !strcmp(attrs->children[i]->text,"c_field_call"))return 1;
    return 0;
}

static inline int xl6ForeignFunctionRead(const XL6_AstNode* node,
    XL6_ForeignCallFacts* output)
{
    bool localReceiver=false,localDrop=false;
    XL6_ForeignCallFacts facts = {0};int countedField=0,retainedResult=0,voidFactory=0,freshFactory=0,outputStatus=0,fieldCall=0;uint64 callbackSpans=0,callbackParameters=0,outputSizes=0,outputViews=0,regions=0,regionObservers=0,packs=0,packText=0,packCstrings=0,nulls=0,spanLimits=0;size_t callbackSpanCount=0,packFields=0;
    uint64 recordFields=0,recordRetains=0,arrayGroups=0,arrayRecords=0,arrayPacks=0,arrayPackOwners=0,callbackGroups=0,callbackGroupOwners=0,snapshots=0,resultSnapshots=0;size_t arrayInputs=0,arrayFields=0;
    uint64 upperCallbackSpans=0,upperCallbacks=0;
    const XL6_AstNode* attributes = xl6ForeignFunctionAttributes(node);
    for (size_t i = 0; attributes && i < attributes->childCount; ++i) {
        const XL6_AstNode* attr = attributes->children[i];
        int32 index;
        if(attr && attr->text && !strcmp(attr->text,"c_data_snapshot_result")){
            uint32 ordinal;
            if(!xl6ForeignResultDataSnapshotRead(attr,&ordinal) || (resultSnapshots&(UINT64_C(1)<<ordinal)))return 0;
            resultSnapshots|=UINT64_C(1)<<ordinal;continue;
        }
        if(attr && attr->text && !strcmp(attr->text,"c_data_snapshot")){
            uint32 p;
            if(!xl6ForeignDataSnapshotRead(attr,&p) || (snapshots&(UINT64_C(1)<<p)))return 0;
            snapshots|=UINT64_C(1)<<p;continue;
        }
        if(attr && attr->text && !strcmp(attr->text,"c_array_pack")){
            uint32 key,physical;
            if(!xl6ForeignArrayPackRead(attr,&key,&physical,NULL,0,NULL,0) || (arrayPacks&(UINT64_C(1)<<key)))return 0;
            arrayPacks|=UINT64_C(1)<<key;arrayPackOwners|=UINT64_C(1)<<physical;continue;
        }
        if(attr && attr->text && !strcmp(attr->text,"c_array_group")){
            XL6_ForeignArrayGroupContract row;
            if(!xl6ForeignArrayGroupRead(attr,&row) || (arrayGroups&(UINT64_C(1)<<row.physicalIndex)))return 0;
            arrayGroups|=UINT64_C(1)<<row.physicalIndex;continue;
        }
        if(attr && attr->text && !strcmp(attr->text,"c_array_input")){
            XL6_ForeignArrayInputContract row;if(!xl6ForeignArrayInputRead(attr,&row))return 0;
            ++arrayInputs;continue;
        }
        if(attr && attr->text && !strcmp(attr->text,"c_array_record")){
            uint32 slot;char name[64];
            if(!xl6ForeignArrayRecordRead(attr,&slot,name,sizeof(name)) || (arrayRecords&(UINT64_C(1)<<slot)))return 0;
            arrayRecords|=UINT64_C(1)<<slot;continue;
        }
        if(attr && attr->text && (!strcmp(attr->text,"c_array_field") || !strcmp(attr->text,"c_array_span_field") || !strcmp(attr->text,"c_array_size"))){
            XL6_ForeignArrayFieldContract row;if(!xl6ForeignArrayFieldRead(attr,&row))return 0;
            ++arrayFields;continue;
        }
        if(attr && attr->text && !strcmp(attr->text,"c_pack")){
            XL6_ForeignPackContract row;
            if(!xl6ForeignPackRead(attr,&row) || (packs&(UINT64_C(1)<<row.physicalIndex)))return 0;
            packs|=UINT64_C(1)<<row.physicalIndex;continue;
        }
        if(attr && attr->text && !strcmp(attr->text,"c_pack_callback_group")){
            XL6_ForeignPackContract row;
            if(!xl6ForeignPackCallbackGroupRead(attr,&row) ||
                (callbackGroups&(UINT64_C(1)<<row.physicalIndex)) ||
                (callbackGroupOwners&(UINT64_C(1)<<(row.callbackOwnerPhysicalIndexPlusOne-1))))return 0;
            callbackGroups|=UINT64_C(1)<<row.physicalIndex;
            callbackGroupOwners|=UINT64_C(1)<<(row.callbackOwnerPhysicalIndexPlusOne-1);continue;
        }
        if(attr && attr->text && (!strcmp(attr->text,"c_null") || !strcmp(attr->text,"c_code_owner"))){
            XL6_ForeignFixedInputContract row;
            if(!xl6ForeignFixedInputRead(attr,&row) || (nulls&(UINT64_C(1)<<row.physicalIndex)))return 0;
            nulls|=UINT64_C(1)<<row.physicalIndex;continue;
        }
        if(attr && attr->text && (!strcmp(attr->text,"c_pack_field") || !strcmp(attr->text,"c_pack_size") || !strcmp(attr->text,"c_pack_record"))){
            XL6_ForeignPackFieldContract row;
            if(!xl6ForeignPackFieldRead(attr,&row))return 0;
            ++packFields;
            if(row.kind==XL6_FOREIGN_PACK_FIELD_TEXT_DATA || row.kind==XL6_FOREIGN_PACK_FIELD_TEXT_SIZE)packText|=UINT64_C(1)<<row.parameter;
            if(row.kind==XL6_FOREIGN_PACK_FIELD_C_STRING)packCstrings|=UINT64_C(1)<<row.parameter;
            continue;
        }
        if(attr && attr->text && !strcmp(attr->text,"c_region")){
            XL6_ForeignRegionContract row;
            if(!xl6ForeignRegionRead(attr,&row) || (regions&(UINT64_C(1)<<row.physicalIndex)))return 0;
            regions|=UINT64_C(1)<<row.physicalIndex;continue;
        }
        if(attr && attr->text && !strcmp(attr->text,"c_region_observer")){
            XL6_ForeignRegionObserverContract row;
            if(!xl6ForeignRegionObserverRead(attr,&row) || (regionObservers&(UINT64_C(1)<<row.regionPhysicalIndex)))return 0;
            regionObservers|=UINT64_C(1)<<row.regionPhysicalIndex;continue;
        }
        if(attr && attr->text && !strcmp(attr->text,"c_field_call")){
            if(fieldCall || !xl6ForeignFieldCallRead(node,attr,NULL))return 0;
            fieldCall=1;continue;
        }
        if(attr && attr->text && !strcmp(attr->text,"header")){
            char header[256];
            if(!xl6ForeignFunctionHeaderRead(attr,header,sizeof(header)) || (node->flags&XL6_AST_FLAG_FOREIGN_FIELD))return 0;
            for(size_t j=0;j<i;++j)if(attributes->children[j] && attributes->children[j]->text &&
                !strcmp(attributes->children[j]->text,"header"))return 0;
            continue;
        }
        if(attr && attr->text && !strcmp(attr->text,"c_status")){
            if(outputStatus || attr->childCount!=1 || !xl6ForeignDecimalInt(attr->children[0],&facts.successCode))return 0;
            outputStatus=1;continue;
        }
        if(attr && attr->text && (!strcmp(attr->text,"c_output_bytes") || !strcmp(attr->text,"c_output_text"))){
            XL6_ForeignOwnedOutputContract row;
            if(facts.outputIndexPlusOne || !xl6ForeignOwnedOutputRead(attr,&row))return 0;
            facts.outputIndexPlusOne=row.dataIndex+1;
            facts.valueOutput=row.kind==XL6_FOREIGN_OWNED_OUTPUT_TEXT ? XL6_FOREIGN_VALUE_OUTPUT_OWNED_TEXT_STATUS:XL6_FOREIGN_VALUE_OUTPUT_OWNED_BYTES_STATUS;
            if(row.trustedUtf8)facts.valueOutput|=XL6_FOREIGN_VALUE_OUTPUT_AUDITED;
            facts.successCode=row.successCode;continue;
        }
        if(attr && attr->text && !strcmp(attr->text,"c_owned_sequence")){
            XL6_ForeignNativeSequenceContract row;
            if(facts.outputIndexPlusOne || !xl6ForeignNativeSequenceRead(attr,&row))return 0;
            facts.outputIndexPlusOne=row.dataIndex+1;
            facts.valueOutput=XL6_FOREIGN_VALUE_OUTPUT_NATIVE_SEQUENCE_STATUS;
            facts.successCode=row.successCode;continue;
        }
        if(attr && attr->text && !strcmp(attr->text,"c_outputs")){
            uint32 slots[64];size_t outputs;
            if(facts.outputIndexPlusOne || !xl6ForeignMultiOutputRead(attr,slots,&outputs))return 0;
            int returned=slots[0]==UINT32_MAX;
            facts.outputIndexPlusOne=slots[returned]+1;
            facts.valueOutput=returned ? XL6_FOREIGN_VALUE_OUTPUT_MULTI_INT_VALUE:XL6_FOREIGN_VALUE_OUTPUT_MULTI_VOID;continue;
        }
        if(attr && attr->text && !strcmp(attr->text,"c_output_record")){
            XL6_ForeignOutputRecordContract row;
            if(facts.outputIndexPlusOne || !xl6ForeignOutputRecordRead(attr,&row))return 0;
            facts.outputIndexPlusOne=row.physicalIndex+1;facts.valueOutput=XL6_FOREIGN_VALUE_OUTPUT_RECORD_VOID;continue;
        }
        if(attr && attr->text && !strcmp(attr->text,"c_output_field")){
            XL6_ForeignOutputFieldContract row;XL6_ForeignOutputViewContract view;
            if(!xl6ForeignOutputFieldRead(attr,&row,&view) || (recordFields&(UINT64_C(1)<<row.ordinal)))return 0;
            for(size_t j=0;j<i;++j){XL6_ForeignOutputFieldContract previous;
                if(xl6ForeignOutputFieldRead(attributes->children[j],&previous,NULL) && xl6ForeignPackPathsOverlap(row.field,previous.field))return 0;}
            recordFields|=UINT64_C(1)<<row.ordinal;
            if(view.conversion)recordRetains|=UINT64_C(1)<<row.ordinal;
            continue;
        }
        if(attr && attr->text && !strcmp(attr->text,"c_output_size")){
            XL6_ForeignOutputSizeContract row;
            if(!xl6ForeignOutputSizeRead(attr,&row) || (outputSizes&(UINT64_C(1)<<row.physicalIndex)))return 0;
            outputSizes|=UINT64_C(1)<<row.physicalIndex;continue;
        }
        if(attr && attr->text && (!strcmp(attr->text,"c_output_view") || !strcmp(attr->text,"c_output_retain"))){
            XL6_ForeignOutputViewContract row;
            if(!xl6ForeignOutputViewRead(attr,&row) || (outputViews&(UINT64_C(1)<<row.physicalIndex)))return 0;
            outputViews|=UINT64_C(1)<<row.physicalIndex;continue;
        }
        if(attr && attr->text && !strcmp(attr->text,"c_value")){
            XL6_ForeignValueContract row;
            if(!xl6ForeignValueRead(attr,&row))return 0;
            continue;
        }
        if(attr && attr->text && !strcmp(attr->text,"c_const")){
            if(!xl6ForeignPointerQualifierRead(attr,NULL))return 0;
            continue;
        }
        if(xl6ForeignCallbackProjectionAttribute(attr)){
            XL6_ForeignCallbackSpanContract row;
            if(!xl6ForeignCallbackSpanRead(attr,&row))return 0;
            if(callbackSpanCount==64)return 0;
            if(row.parameter<64)callbackSpans|=UINT64_C(1)<<row.parameter;
            else upperCallbackSpans|=UINT64_C(1)<<(row.parameter-64);
            ++callbackSpanCount;continue;
        }
        if(attr && attr->text && !strcmp(attr->text,"c_retain")){
            if(retainedResult || !xl6ForeignRetainRead(attr,NULL))return 0;
            retainedResult=1;continue;
        }
        if(attr && attr->text && !strcmp(attr->text,"c_inplace")){
            if(facts.inplaceOutput || !xl6ForeignStorageRead(attr,NULL))return 0;
            facts.inplaceOutput=XL6_FOREIGN_INPLACE_STATUS;continue;
        }
        if(attr && attr->text && !strcmp(attr->text,"c_deref")){
            if(attr->childCount || facts.receiverDereference)return 0;
            facts.receiverDereference=1;continue;
        }
        if(attr && attr->text && !strcmp(attr->text,"c_length")){
            XL6_ForeignFieldLengthContract length;
            if(countedField || !xl6ForeignFieldLengthRead(attr,&length))return 0;
            countedField=length.countAbi;continue;
        }
        if (attr && attr->text && !strcmp(attr->text, "c_result")) {
            const XL6_AstNode* value = attr->childCount ? attr->children[0] : NULL;
            if (facts.borrowedViewResult || localDrop || !value || value->kind != XL6_AST_STRING || !value->text) return 0;
            if (!strcmp(value->text,"\"local_drop\"")) {
                unsigned required=XL6_AST_FLAG_FOREIGN_NONBLOCKING|XL6_AST_FLAG_FOREIGN_NO_RAISE;
                if (attr->childCount!=1 || node->kind!=XL6_AST_EXTERN_FUNC ||
                    (node->flags&required)!=required || (node->flags&XL6_AST_FLAG_FOREIGN_PURE)) return 0;
                localDrop=true;
                continue;
            }
            if (!strcmp(value->text, "\"text_view\"")) facts.borrowedViewResult = XL6_FOREIGN_VIEW_RESULT_TEXT;
            else if (!strcmp(value->text, "\"cstring\"")) facts.borrowedViewResult = XL6_FOREIGN_VIEW_RESULT_CSTRING;
            else if (!strcmp(value->text, "\"bytes_view\"")) facts.borrowedViewResult = XL6_FOREIGN_VIEW_RESULT_BYTES;
            else if (!strcmp(value->text, "\"borrowed_value\"")) facts.borrowedViewResult = XL6_FOREIGN_VIEW_RESULT_BORROWED_VALUE;
            else if (!strcmp(value->text, "\"owned_view\"")) facts.borrowedViewResult = XL6_FOREIGN_VIEW_RESULT_OWNED_NATIVE;
            else if (!strcmp(value->text, "\"retained_view\"")) facts.borrowedViewResult = XL6_FOREIGN_VIEW_RESULT_RETAINED_NATIVE;
            else if (!strcmp(value->text, "\"owner_view\"")) facts.borrowedViewResult = XL6_FOREIGN_VIEW_RESULT_OWNER_NATIVE;
            else if (!strcmp(value->text, "\"existing_root\"")) facts.borrowedViewResult = XL6_FOREIGN_VIEW_RESULT_EXISTING_ROOT;
            else if (!strcmp(value->text, "\"bool_status\"")) facts.borrowedViewResult = XL6_FOREIGN_VIEW_RESULT_BOOL_STATUS;
            else if (!strcmp(value->text, "\"scope_view\"")) facts.borrowedViewResult = XL6_FOREIGN_VIEW_RESULT_SCOPE_NATIVE;
            else if (!strcmp(value->text, "\"status\"")) facts.borrowedViewResult = XL6_FOREIGN_VIEW_RESULT_INT_STATUS;
            else if (!strcmp(value->text, "\"integer_min\"")) facts.borrowedViewResult = XL6_FOREIGN_VIEW_RESULT_INTEGER_MIN;
            else return 0;
            if(facts.borrowedViewResult==XL6_FOREIGN_VIEW_RESULT_OWNER_NATIVE || facts.borrowedViewResult==XL6_FOREIGN_VIEW_RESULT_SCOPE_NATIVE){
                int32 source;
                if(attr->childCount!=2 || !xl6ForeignDecimalInt(attr->children[1],&source) || source<0 || source>=64)return 0;
                facts.resultOwnerIndexPlusOne=(uint32)source+1;
            }else if(facts.borrowedViewResult==XL6_FOREIGN_VIEW_RESULT_INT_STATUS ||
                facts.borrowedViewResult==XL6_FOREIGN_VIEW_RESULT_INTEGER_MIN){
                if(attr->childCount<2 || attr->childCount>3 || !xl6ForeignDecimalInt(attr->children[1],&facts.successCode))return 0;
                if(attr->childCount==3){
                    const XL6_AstNode* contract=attr->children[2];
                    if(facts.borrowedViewResult!=XL6_FOREIGN_VIEW_RESULT_INT_STATUS ||
                        !contract || contract->kind!=XL6_AST_NAME || !contract->text)return 0;
                    if(!strcmp(contract->text,"local_leaf")){
                        if(!(node->flags&XL6_AST_FLAG_FOREIGN_NONBLOCKING))return 0;
                        facts.borrowedViewResult=XL6_FOREIGN_VIEW_RESULT_LOCAL_STATUS_LEAF;
                    }else if(strcmp(contract->text,"local"))return 0;
                    localReceiver=true;
                }
            }else if(attr->childCount!=1)return 0;
            continue;
        }
        if (!attr || !attr->text || !attr->childCount ||
            !xl6ForeignDecimalInt(attr->children[0], &index) || index < 0 || index >= XL6_FOREIGN_PACK_LOGICAL_LIMIT) return 0;
        if(index>=64){
            XL6_ForeignParameterContract callback;
            XL6_ForeignPackContract pack;
            uint64 bit=UINT64_C(1)<<(index-64);
            if(!xl6ForeignParameterRead(attr,&callback) || callback.kind!=XL6_FOREIGN_PARAMETER_RETAINED_CALLBACK ||
                (upperCallbacks&bit) || !xl6ForeignPackForParameter(node,(size_t)index,&pack) || !pack.callbackOwnerPhysicalIndexPlusOne)return 0;
            upperCallbacks|=bit;
            continue;
        }
        if (!strcmp(attr->text,"c_span") || !strcmp(attr->text,"c_owned_callback") || !strcmp(attr->text,"c_sync_callback")) {
            XL6_ForeignParameterContract contract;
            uint64 bit=UINT64_C(1)<<index;
            if(!xl6ForeignParameterRead(attr,&contract) || ((facts.physicalPairs|facts.retainedCallbacks)&bit))return 0;
            if(contract.kind==XL6_FOREIGN_PARAMETER_RETAINED_CALLBACK)facts.retainedCallbacks|=bit;
            else facts.physicalPairs|=bit;
            if(contract.kind!=XL6_FOREIGN_PARAMETER_SPAN)callbackParameters|=bit;
            if(contract.spanLimitIndexPlusOne){
                spanLimits|=UINT64_C(1)<<(contract.spanLimitIndexPlusOne-1);
                ++facts.spanPrefixCount;
            }
        } else if (!strcmp(attr->text, "c_text_view")) {
            uint64 bit = UINT64_C(1) << index;
            if (attr->childCount != 1 || (facts.textViews & bit)) return 0;
            facts.textViews |= bit;
        } else if (!strcmp(attr->text, "c_bytes_view")) {
            uint64 bit = UINT64_C(1) << index;
            if (attr->childCount != 1 || (facts.bytesViews & bit)) return 0;
            facts.bytesViews |= bit;
        } else if (!strcmp(attr->text,"c_cstr")) {
            uint64 bit = UINT64_C(1) << index;
            if (attr->childCount != 1 || (facts.terminatedStrings & bit)) return 0;
            facts.terminatedStrings |= bit;
        } else if(!strcmp(attr->text,"c_control")){
            uint64 bit=UINT64_C(1)<<index;
            if(attr->childCount!=1 || (facts.controlViews&bit))return 0;
            facts.controlViews|=bit;
        } else if (!strcmp(attr->text, "c_ref")) {
            uint64 bit = UINT64_C(1) << index;
            if (attr->childCount != 1 || (facts.constAggregateAddresses & bit)) return 0;
            facts.constAggregateAddresses |= bit;
        } else if (!strcmp(attr->text, "c_static_callback")) {
            uint64 bit = UINT64_C(1) << index;
            if (attr->childCount != 1 || (facts.staticCallbackAddresses & bit)) return 0;
            facts.staticCallbackAddresses |= bit;
        } else if (!strcmp(attr->text,"c_output")) {
            if(facts.outputIndexPlusOne || attr->childCount<1 || attr->childCount>3 ||
                (attr->childCount>=2 && !xl6ForeignDecimalInt(attr->children[1],&facts.successCode)))return 0;
            facts.outputIndexPlusOne=(uint32)index+1;
            facts.valueOutput=attr->childCount==1 ? XL6_FOREIGN_VALUE_OUTPUT_VOID : XL6_FOREIGN_VALUE_OUTPUT_STATUS;
            if(attr->childCount==3){
                const XL6_AstNode* contract=attr->children[2];
                if(!contract || contract->kind!=XL6_AST_NAME || !contract->text)return 0;
                if(!strcmp(contract->text,"leaf"))facts.valueOutput|=XL6_FOREIGN_VALUE_OUTPUT_STATUS_LEAF;
                else if(!strcmp(contract->text,"read"))facts.valueOutput|=XL6_FOREIGN_VALUE_OUTPUT_AUDITED;
                else return 0;
            }
        } else if (!strcmp(attr->text, "factory")) {
            if(facts.outputIndexPlusOne || attr->childCount<2 || attr->childCount>4)return 0;
            freshFactory=attr->childCount==4;
            if(freshFactory && (index || !attr->children[2] || attr->children[2]->kind!=XL6_AST_NAME ||
                !attr->children[2]->text || strcmp(attr->children[2]->text,"fresh")))return 0;
            voidFactory=attr->childCount==2;
            const XL6_AstNode* rollback=attr->children[attr->childCount-1];
            if((!voidFactory && !xl6ForeignDecimalInt(attr->children[1],&facts.successCode)) ||
                !rollback || rollback->kind!=XL6_AST_NAME || !rollback->text)return 0;
            facts.outputIndexPlusOne=(uint32)index+1;
            facts.rollbackSymbol=rollback->semanticSymbolId;
        } else return 0;
    }
    if(fieldCall && (node->kind!=XL6_AST_NATIVE_EXTERN_FUNC ||
        (node->flags&(XL6_AST_FLAG_STATIC|XL6_AST_FLAG_FOREIGN_FIELD)) || facts.receiverDereference ||
        facts.controlViews || (facts.outputIndexPlusOne && facts.outputIndexPlusOne==1)))return 0;
    if(outputStatus){
        if(facts.valueOutput==XL6_FOREIGN_VALUE_OUTPUT_RECORD_VOID)facts.valueOutput=XL6_FOREIGN_VALUE_OUTPUT_RECORD_STATUS;
        else if(facts.valueOutput==XL6_FOREIGN_VALUE_OUTPUT_MULTI_VOID)facts.valueOutput=XL6_FOREIGN_VALUE_OUTPUT_MULTI_STATUS;
        else return 0;
    }
    if(xl6ForeignValueOutputIsRecord(facts.valueOutput)){
        if(!recordFields || outputViews)return 0;
    }else if(recordFields)return 0;
    if((outputSizes|outputViews) && (!facts.valueOutput || (outputSizes&outputViews)))return 0;
    if(voidFactory){
        if(facts.inplaceOutput!=XL6_FOREIGN_INPLACE_STATUS)return 0;
        facts.inplaceOutput=XL6_FOREIGN_INPLACE_VOID;
    }
    if((callbackSpans&~callbackParameters) || (upperCallbackSpans&~upperCallbacks))return 0;
    int nativeSequence=xl6ForeignValueOutputBase(facts.valueOutput)==XL6_FOREIGN_VALUE_OUTPUT_NATIVE_SEQUENCE_STATUS;
    if(retainedResult!=((facts.borrowedViewResult==XL6_FOREIGN_VIEW_RESULT_RETAINED_NATIVE)||nativeSequence) ||
        (retainedResult && !nativeSequence && (facts.outputIndexPlusOne || facts.inplaceOutput || facts.receiverDereference || facts.valueOutput)))return 0;
    if(nativeSequence && (facts.borrowedViewResult || facts.inplaceOutput || facts.receiverDereference ||
        outputSizes || outputViews || recordFields || outputStatus))return 0;
    if(xl6ForeignValueOutputIsOwned(facts.valueOutput) &&
        (facts.borrowedViewResult || facts.inplaceOutput || facts.receiverDereference ||
         outputSizes || outputViews || recordFields || outputStatus || retainedResult ||
         (node->flags&(XL6_AST_FLAG_FOREIGN_PURE|XL6_AST_FLAG_FOREIGN_FIELD|XL6_AST_FLAG_FOREIGN_OWNED_STRING))))return 0;
    if(facts.receiverDereference && ((node->flags&XL6_AST_FLAG_FOREIGN_FIELD) || facts.valueOutput || facts.outputIndexPlusOne))return 0;
    if(facts.inplaceOutput && (!facts.outputIndexPlusOne || facts.valueOutput ||
        facts.borrowedViewResult!=XL6_FOREIGN_VIEW_RESULT_OWNED_NATIVE ||
        (node->flags&XL6_AST_FLAG_FOREIGN_FIELD) || facts.receiverDereference))return 0;
    if(countedField){
        if(!(node->flags&XL6_AST_FLAG_FOREIGN_FIELD) || node->kind!=XL6_AST_GET || facts.outputIndexPlusOne)return 0;
        if(facts.borrowedViewResult==XL6_FOREIGN_VIEW_RESULT_TEXT)facts.borrowedViewResult=XL6_FOREIGN_VIEW_RESULT_TEXT_FIELD;
        else if(facts.borrowedViewResult==XL6_FOREIGN_VIEW_RESULT_BYTES &&
            countedField!=XL6_FOREIGN_FIELD_COUNT_INT_OR_CSTRING)facts.borrowedViewResult=XL6_FOREIGN_VIEW_RESULT_BYTES_FIELD;
        else return 0;
    }
    if(((packFields!=0 || arrayPacks!=0)!=(packs!=0)) || (packText&facts.textViews) || (packCstrings&facts.terminatedStrings))return 0;
    facts.textViews|=packText;facts.terminatedStrings|=packCstrings;
    if (((facts.physicalPairs|facts.retainedCallbacks) & (facts.terminatedStrings|facts.textViews|facts.bytesViews|facts.constAggregateAddresses|facts.staticCallbackAddresses)) ||
        (facts.terminatedStrings & (facts.textViews | facts.bytesViews | facts.constAggregateAddresses | facts.staticCallbackAddresses)) ||
        (facts.textViews & (facts.constAggregateAddresses | facts.staticCallbackAddresses | facts.bytesViews)) ||
        (facts.bytesViews & (facts.constAggregateAddresses | facts.staticCallbackAddresses)) ||
        (facts.borrowedViewResult && facts.borrowedViewResult<=XL6_FOREIGN_VIEW_RESULT_BYTES && facts.outputIndexPlusOne) ||
        (facts.valueOutput && facts.borrowedViewResult && !xl6ForeignBorrowedOwnerOutput(&facts) &&
         !(xl6ForeignValueOutputHasReturn(facts.valueOutput) && facts.borrowedViewResult==XL6_FOREIGN_VIEW_RESULT_INTEGER_MIN))) return 0;
    if(xl6ForeignBorrowedOwnerOutput(&facts) && (outputSizes || outputViews))return 0;
    if(outputSizes)facts.valueOutput|=XL6_FOREIGN_VALUE_OUTPUT_SIZE_INITIALIZED;
    if(outputViews || recordRetains)facts.valueOutput|=XL6_FOREIGN_VALUE_OUTPUT_VIEW_CONVERTED;
    if((regionObservers&~regions) || (regions && ((node->flags&XL6_AST_FLAG_FOREIGN_FIELD) || facts.receiverDereference)) ||
        (packs && (regions || (node->flags&XL6_AST_FLAG_FOREIGN_FIELD) || facts.receiverDereference)) ||
        !xl6ForeignInputMappingsSet(callbackSpanCount,regions!=0,packs!=0,&facts.inputMappingFacts))return 0;
    if(freshFactory){
        if(facts.borrowedViewResult!=XL6_FOREIGN_VIEW_RESULT_OWNED_NATIVE || facts.inplaceOutput ||
            facts.valueOutput || facts.receiverDereference || facts.resultOwnerIndexPlusOne)return 0;
        facts.inputMappingFacts|=XL6_FOREIGN_FRESH_FACTORY;
    }
    if((callbackGroups&~packs) || (callbackGroupOwners&(packs|nulls|regions|(arrayGroups&~arrayPacks))) ||
        (arrayRecords&~arrayGroups) || (arrayPacks&~arrayRecords) || (arrayPackOwners&~packs) || (!arrayGroups && (arrayInputs || arrayFields || arrayPacks)) ||
        (arrayGroups && (regions || (node->flags&XL6_AST_FLAG_FOREIGN_FIELD) || facts.receiverDereference)))return 0;
    if(arrayGroups)facts.inputMappingFacts|=XL6_FOREIGN_INPUT_ARRAY_GROUPS_PRESENT;
    if(arrayPacks)facts.inputMappingFacts|=XL6_FOREIGN_INPUT_ARRAY_PACKS_PRESENT;
    if(nulls)facts.inputMappingFacts|=XL6_FOREIGN_INPUT_FIXED_PRESENT;
    if(snapshots){
        facts.inputMappingFacts|=XL6_FOREIGN_INPUT_DATA_SNAPSHOTS_PRESENT;
        for(uint64 bits=snapshots;bits;bits&=bits-1)++facts.dataSnapshotCount;
    }
    if(resultSnapshots){
        facts.inputMappingFacts|=XL6_FOREIGN_RESULT_DATA_SNAPSHOTS_PRESENT;
        for(uint64 bits=resultSnapshots;bits;bits&=bits-1)++facts.dataSnapshotCount;
    }
    if(spanLimits){
        if((spanLimits&(facts.physicalPairs|facts.retainedCallbacks|facts.terminatedStrings|facts.textViews|
                facts.bytesViews|facts.constAggregateAddresses|facts.staticCallbackAddresses)) ||
            (node->flags&XL6_AST_FLAG_FOREIGN_FIELD) || facts.receiverDereference)return 0;
        for(size_t i=0;attributes && i<attributes->childCount;++i){
            XL6_ForeignPackContract pack;XL6_ForeignArrayGroupContract group;
            if(xl6ForeignPackRead(attributes->children[i],&pack))
                for(size_t p=pack.firstParameter;p<pack.firstParameter+pack.parameterCount;++p)
                    if(p<64 && (spanLimits&(UINT64_C(1)<<p)))return 0;
            if(xl6ForeignArrayGroupRead(attributes->children[i],&group))
                for(size_t p=group.firstParameter;p<=group.firstParameter+group.arrayCount;++p)
                    if(p<64 && (spanLimits&(UINT64_C(1)<<p)))return 0;
        }
        facts.inputMappingFacts|=XL6_FOREIGN_INPUT_SPAN_PREFIXES_PRESENT;
    }
    if(localReceiver){
        XL6_ForeignCallFacts method={0};
        method.borrowedViewResult=facts.borrowedViewResult;
        method.successCode=facts.successCode;
        if(node->kind!=XL6_AST_NATIVE_EXTERN_FUNC || (node->flags&(XL6_AST_FLAG_STATIC|XL6_AST_FLAG_FOREIGN_FIELD)) ||
            !(node->flags&XL6_AST_FLAG_FOREIGN_NO_RAISE) || fieldCall || !xl6ForeignCallFactsEqual(&facts,&method))return 0;
        facts.inputMappingFacts|=XL6_FOREIGN_LOCAL_RECEIVER;
    }
    if (localDrop) {
        const XL6_ForeignCallFacts empty={0};
        if (!xl6ForeignCallFactsEqual(&facts,&empty)) return 0;
        facts.inputMappingFacts=XL6_FOREIGN_LOCAL_DROP;
    }
    if(xl6ForeignValueOutputIsStatusLeaf(facts.valueOutput) || xl6ForeignValueOutputIsStatusRead(facts.valueOutput)){
        unsigned required=XL6_AST_FLAG_FOREIGN_NONBLOCKING|XL6_AST_FLAG_FOREIGN_NO_RAISE;
        if(xl6ForeignValueOutputIsStatusLeaf(facts.valueOutput))required|=XL6_AST_FLAG_FOREIGN_PURE;
        XL6_ForeignCallFacts leaf={0};
        leaf.valueOutput=facts.valueOutput;
        leaf.outputIndexPlusOne=facts.outputIndexPlusOne;
        leaf.successCode=facts.successCode;
        if(node->kind!=XL6_AST_NATIVE_EXTERN_FUNC || (node->flags&(XL6_AST_FLAG_STATIC|XL6_AST_FLAG_FOREIGN_FIELD)) ||
            (node->flags&required)!=required || fieldCall || facts.outputIndexPlusOne<2 ||
            !xl6ForeignCallFactsEqual(&facts,&leaf))return 0;
    }
    if (output) *output = facts;
    return 1;
}

static inline int xl6ForeignFunctionDereferences(const XL6_AstNode* node)
{XL6_ForeignCallFacts facts={0};return xl6ForeignFunctionRead(node,&facts) && facts.receiverDereference;}

/* Parser-owned fixed C array vocabulary. '$' is not a source identifier, so
 * the family is introduced only by a checked field declarator, not by an
 * arbitrary user spelling. Extents remain ordinary exact type identities in
 * the frontend; XLIR stores the decoded extent as a closed numeric fact. */
static inline int xl6ForeignArrayExtent(const char* name, uint64* extent)
{
    static const char prefix[] = "c_array$";
    uint64 value = 0;
    if (!name || strncmp(name, prefix, sizeof(prefix)-1)) return 0;
    const unsigned char* p = (const unsigned char*)name + sizeof(prefix)-1;
    if (!*p || *p == '0') return 0;
    for (; *p; ++p) {
        if (*p < '0' || *p > '9' || value > (UINT32_MAX - (*p - '0')) / 10u) return 0;
        value = value * 10u + (*p - '0');
    }
    if (!value) return 0;
    if (extent) *extent = value;
    return 1;
}

static inline int xl6ForeignIdentifier(const char* text)
{
    const unsigned char* p = (const unsigned char*)text;
    if (!p || !((*p >= 'A' && *p <= 'Z') ||
                (*p >= 'a' && *p <= 'z') || *p == '_')) return 0;
    while (*++p)
        if (!((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z') ||
              (*p >= '0' && *p <= '9') || *p == '_')) return 0;
    return 1;
}

/* A typedef naming a pointer, or a bounded ordinary C pointer declarator.
 * No parentheses, arrays, preprocessor tokens or arbitrary C expressions.
 * Pointee qualifications remain part of the exact physical call signature. */
static inline int xl6ForeignPointerSpelling(const char* text)
{
    char identifier[64];
    const char* p = text;
    size_t size = 0, pointers = 0;
    if (xl6ForeignIdentifier(text)) return 1;
    if (!p) return 0;
    if (!strncmp(p, "const ", 6)) p += 6;
    if (!strncmp(p, "struct ", 7)) p += 7;
    else if (!strncmp(p, "union ", 6)) p += 6;
    while (*p && *p != ' ' && *p != '*') {
        if (size + 1 >= sizeof(identifier)) return 0;
        identifier[size++] = *p++;
    }
    identifier[size] = 0;
    if (!xl6ForeignIdentifier(identifier)) return 0;
    while (*p == ' ') ++p;
    while (*p == '*') {
        if (++pointers > 8) return 0;
        ++p;
        while (*p == ' ') ++p;
    }
    return pointers && !*p;
}
static inline int xl6ForeignSinglePointerSpelling(const char* text)
{
    const char* pointer=text ? strchr(text,'*'):NULL;
    return pointer && !strchr(pointer+1,'*') && xl6ForeignPointerSpelling(text);
}

static inline int xl6ForeignQuotedText(const XL6_AstNode* node,
    char* output, size_t capacity)
{
    size_t size;
    const char* text = node ? node->text : NULL;
    if (!text || !output || !capacity) return 0;
    size = strlen(text);
    if (size < 2 || text[0] != '"' || text[size-1] != '"' ||
        size - 2 >= capacity) return 0;
    /* Header/type metadata is deliberately a plain portable spelling, not
     * executable C or an escaped language string. */
    for (size_t i = 1; i + 1 < size; ++i)
        if ((unsigned char)text[i] < 32 || text[i] == '\\' || text[i] == '"') return 0;
    memcpy(output, text + 1, size - 2);
    output[size - 2] = 0;
    return 1;
}

static inline int xl6ForeignHeaderName(const char* text)
{
    if (!text || !*text || *text == '/' || strstr(text, "..")) return 0;
    for (const unsigned char* p = (const unsigned char*)text; *p; ++p)
        if (!((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z') ||
              (*p >= '0' && *p <= '9') || *p == '_' || *p == '-' ||
              *p == '.' || *p == '/')) return 0;
    return 1;
}

/* 0: ordinary declaration; 1: valid external view; -1: malformed contract.
 * Keep parsing/semantic diagnostics and the AST->IR handoff on one schema. */
static inline int xl6ForeignClassRead(const XL6_AstNode* node,
    XL6_ForeignClassDecl* output, const char** error)
{
    XL6_ForeignClassDecl result = {0};
    const XL6_AstNode* declaration;
    unsigned seen = 0;
    if (!node || node->kind != XL6_AST_CLASS ||
        !(node->flags & XL6_AST_FLAG_EXTERN)) return 0;
    if (error) *error = "invalid external class declaration contract";
    if (node->childCount != 4 || !(declaration = node->children[3]) ||
        declaration->kind != XL6_AST_FIELD_ATTR || !declaration->text ||
        strcmp(declaration->text, "c_type") || declaration->childCount < 1 ||
        !xl6ForeignQuotedText(declaration->children[0], result.cName, sizeof(result.cName)) ||
        !xl6ForeignPointerSpelling(result.cName)) return -1;
    for (size_t i = 1; i < declaration->childCount; ++i) {
        const XL6_AstNode* attr = declaration->children[i];
        char value[256];
        if(attr && attr->kind==XL6_AST_FIELD_ATTR && attr->text && !strcmp(attr->text,"owner")){
            const XL6_AstNode* name=attr->childCount==1 ? attr->children[0] : NULL;
            if((seen&16) || !name || name->kind!=XL6_AST_NAME || !name->text ||
                strlen(name->text)>=sizeof(result.owner))return -1;
            strcpy(result.owner,name->text);result.ownerSymbol=name->semanticSymbolId;seen|=16;continue;
        }
        if (!attr || attr->kind != XL6_AST_FIELD_ATTR || !attr->text ||
            attr->childCount != 1 ||
            !xl6ForeignQuotedText(attr->children[0], value, sizeof(value))) return -1;
        if (!strcmp(attr->text, "header")) {
            if ((seen & 1) || !xl6ForeignHeaderName(value)) return -1;
            memcpy(result.header, value, strlen(value) + 1); seen |= 1;
        } else if (!strcmp(attr->text, "lifetime")) {
            if (seen & 2) return -1;
            if(!strcmp(value,"caller"))result.lifetime=XL6_FOREIGN_LIFETIME_CALLER;
            else if(!strcmp(value,"owned"))result.lifetime=XL6_FOREIGN_LIFETIME_OWNED;
            else if(!strcmp(value,"owner"))result.lifetime=XL6_FOREIGN_LIFETIME_OWNER;
            else if(!strcmp(value,"callback"))result.lifetime=XL6_FOREIGN_LIFETIME_CALLBACK;
            else return -1;
            seen |= 2;
        } else if(!strcmp(attr->text,"policy")){
            if((seen&4) || !xl6ForeignIdentifier(value) || strlen(value)>=sizeof(result.policy))return -1;
            strcpy(result.policy,value);seen|=4;
        } else if(!strcmp(attr->text,"scope")){
            if((seen&8) || !xl6ForeignIdentifier(value) || strlen(value)>=sizeof(result.scope))return -1;
            strcpy(result.scope,value);seen|=8;
        } else if(!strcmp(attr->text,"watch")){
            if((seen&32) || !xl6ForeignIdentifier(value) || strlen(value)>=sizeof(result.watch))return -1;
            strcpy(result.watch,value);seen|=32;
        } else if(!strcmp(attr->text,"domain")){
            if((seen&64) || !xl6ForeignIdentifier(value) || strlen(value)>=sizeof(result.domain))return -1;
            strcpy(result.domain,value);seen|=64;
        } else return -1;
    }
    unsigned expected=result.lifetime==XL6_FOREIGN_LIFETIME_CALLER ? 3 :
        result.lifetime==XL6_FOREIGN_LIFETIME_OWNED ? ((seen&8)?15:7) :
        result.lifetime==XL6_FOREIGN_LIFETIME_CALLBACK ? ((seen&16)?19:3) : 23;
    if((result.lifetime==XL6_FOREIGN_LIFETIME_OWNED || result.lifetime==XL6_FOREIGN_LIFETIME_OWNER) && (seen&32))expected|=32;
    if(result.lifetime==XL6_FOREIGN_LIFETIME_OWNED && (seen&64))expected|=64;
    if (seen != expected) {
        if (error) *error = "external class requires an exact header/lifetime contract; owned views also need policy/scope, owner views need policy/owner";
        return -1;
    }
    if (output) *output = result;
    return 1;
}

/* C records are trivial values. Their field layout belongs to the named C
 * declaration, and is checked against the ordered language field schema. */
static inline int xl6ForeignRecordFieldRead(const XL6_AstNode* field,
    char* output, size_t capacity, const char** error)
{
    const char* name;
    char alias[256];
    int seen = 0;
    if (error) *error = "C record field accepts one @c_name(\"identifier\") annotation";
    if (!field || field->kind != XL6_AST_FIELD || !field->text ||
        !field->childCount || !output || !capacity) return 0;
    name = field->text;
    for (size_t i = 1; i < field->childCount; ++i) {
        const XL6_AstNode* attr = field->children[i];
        if (!attr || attr->kind != XL6_AST_FIELD_ATTR || !attr->text ||
            strcmp(attr->text, "c_name") || seen++ || attr->childCount != 1 ||
            !xl6ForeignQuotedText(attr->children[0], alias, sizeof(alias)) ||
            !xl6ForeignIdentifier(alias)) return 0;
        name = alias;
    }
    if (!xl6ForeignIdentifier(name) || strlen(name) >= capacity) return 0;
    memcpy(output, name, strlen(name) + 1);
    return 1;
}

static inline int xl6ForeignRecordRead(const XL6_AstNode* node,
    XL6_ForeignClassDecl* output, const char** error)
{
    XL6_ForeignClassDecl result = {0};
    const XL6_AstNode* declaration;
    if (!node || node->kind != XL6_AST_C_RECORD) return 0;
    if (error) *error = "C record requires a C type identifier and one @header(\"...\")";
    if (!(node->flags & XL6_AST_FLAG_EXTERN) || node->childCount != 2 ||
        !(declaration = node->children[1]) ||
        declaration->kind != XL6_AST_FIELD_ATTR || !declaration->text ||
        strcmp(declaration->text, "c_type") || (declaration->childCount != 2 && declaration->childCount != 3) ||
        !xl6ForeignQuotedText(declaration->children[0], result.cName, sizeof(result.cName)) ||
        !xl6ForeignIdentifier(result.cName)) return -1;
    bool headerSeen=false;
    for(size_t i=1;i<declaration->childCount;++i){
        const XL6_AstNode* attr=declaration->children[i];
        if(!attr || attr->kind!=XL6_AST_FIELD_ATTR || !attr->text)return -1;
        if(!strcmp(attr->text,"c_projection")){
            if(result.recordProjection || attr->childCount)return -1;
            result.recordProjection=true;
        }else if(!strcmp(attr->text,"header")){
            if(headerSeen || attr->childCount!=1 ||
                !xl6ForeignQuotedText(attr->children[0],result.header,sizeof(result.header)) ||
                !xl6ForeignHeaderName(result.header))return -1;
            headerSeen=true;
        }else return -1;
    }
    if(!headerSeen)return -1;
    if (output) *output = result;
    return 1;
}

#endif
