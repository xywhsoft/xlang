/* Cursor facts are decoded against original source bytes. Never saved indexes. */
#include "services/semantic_completion.h"
#include "completion_anchor.h"
#include "platform/path.h"
#include "protocol/lsp_wire.h"
#include "platform/utf8.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <limits.h>
#include <ctype.h>
typedef struct point { int line,character; } point;
typedef struct span { int source,start,end; point first,last; } span;
typedef struct endpoint { int source,offset,line,column; point* output; } endpoint;
typedef struct completion_fields {
 xstrview name,detail;
 const xvalue* symbol;
 span selection;
 int wireKind;
} completion_fields;
typedef struct declaration_uri { xvalue* wire; size_t bytes; } declaration_uri;
enum { COMPLETION_SOURCES=512, COMPLETION_WIRE_BYTES=7*1024*1024, COMPLETION_WIRE_RESERVE=16*1024 };
static xstrview sv(const char* s) { return (xstrview){s,strlen(s)}; }
static xvalue* get(const xvalue* o,const char* k) { return o && xrtValueType(o)==XVALUE_OBJECT ? xrtValueObjectGet(o,sv(k)) : NULL; }
static int put(xvalue* o,const char* k,xvalue* v) { return v && xrtValueObjectSetNew(o,sv(k),v); }
static int checkedString(const xvalue* v,xstrview* out)
{
 xstrview s={0};
 if(!v || !xrtValueGetString(v,&s) || s.Size>INT_MAX || memchr(s.Data,0,s.Size) ||
    (s.Size && !xidePlatformUtf8(s.Data,s.Size))) return 0;
 *out=s; return 1;
}
static const char* string(const xvalue* v) { xstrview s={0}; return checkedString(v,&s) ? s.Data : NULL; }
static int equal(const xvalue* v,const char* s) { const char* t=string(v); return t && !strcmp(t,s); }
static int number(const xvalue* v,int64* n,int64 min,int64 max) { return xrtValueGetInt(v,n) && *n>=min && *n<=max; }
static int null(const xvalue* v) { return v && xrtValueType(v)==XVALUE_NULL; }
static int range(const xvalue* value,int source,const xide_semantic_source* sources,size_t count,span* out,endpoint* ends,size_t* used)
{
 if(null(value)) return 1;
 if(!value || source<1 || (size_t)source>count || !(sources[source-1].kind&1)) return 0;
 int64 a,b,sl,sc,el,ec;
 if(!number(get(value,"startOffset"),&a,0,INT_MAX) || !number(get(value,"endOffset"),&b,a,INT_MAX) || !number(get(value,"startLine"),&sl,1,INT_MAX) || !number(get(value,"startColumn"),&sc,1,INT_MAX) || !number(get(value,"endLine"),&el,1,INT_MAX) || !number(get(value,"endColumn"),&ec,1,INT_MAX)) return 0;
 out->source=source; out->start=(int)a; out->end=(int)b;
 ends[(*used)++]=(endpoint){source,(int)a,(int)sl,(int)sc,&out->first};
 ends[(*used)++]=(endpoint){source,(int)b,(int)el,(int)ec,&out->last}; return 1;
}
static int compare(const void* a,const void* b) { const endpoint *x=a,*y=b; return x->source!=y->source ? (x->source>y->source)-(x->source<y->source) : (x->offset>y->offset)-(x->offset<y->offset); }
static size_t sourceSize(const xide_semantic_source* source,const xls_text* index)
{
#ifdef XLS_COMPILER_XRT
 if(index) {
  size_t size=xlsTextSize(index),bom=source->utf16Prefix ? 3 : 0;
  if(size>=bom && xlsTextData(index)+bom==source->text) return size-bom;
 }
#else
 (void)index;
#endif
 return strlen(source->text);
}
static int convert(endpoint* ends,size_t used,const xide_semantic_source* sources,const xls_text* const* indexed)
{
 qsort(ends,used,sizeof(*ends),compare); int source=0,line=1,column=1,character=0; size_t at=0,size=0; const char* text=NULL;
 const xls_text* index=NULL;
 for(size_t i=0;i<used;++i) {
  endpoint* e=&ends[i];
  if(e->source!=source) {
   source=e->source; text=sources[source-1].text; if(!text) return 0;
   index=indexed ? indexed[source-1] : NULL;
   size=sourceSize(&sources[source-1],index); at=0; line=column=1; character=sources[source-1].utf16Prefix;
  }
  if((size_t)e->offset>size || (size_t)e->offset<at || e->line<line) return 0;
#ifdef XLS_COMPILER_XRT
  /* Declarations can be far from the cursor. Skip complete intervening
     lines, retaining the scalar and UTF-16 walk within the target line. */
  if(index && e->line>line && (!at || (size_t)e->offset-at>=128)) {
   size_t start=0,bom=sources[source-1].utf16Prefix ? 3 : 0;
   if(!xlsTextOffset(index,(xls_position){(size_t)e->line-1,0},&start) ||
      start<bom || start-bom<=at || start-bom>(size_t)e->offset) return 0;
   at=start-bom; line=e->line; column=1; character=0;
  }
#endif
  while(at<(size_t)e->offset) {
   unsigned char c=(unsigned char)text[at]; size_t n=c<128 ? 1 : c<0xe0 ? 2 : c<0xf0 ? 3 : 4;
   if(c=='\r' && at+1<size && text[at+1]=='\n') n=2;
   if(n>size-at || at+n>(size_t)e->offset) return 0;
   if(c=='\r' || c=='\n') { ++line; column=1; character=0; } else { ++column; character+=n==4 ? 2 : 1; }
   at+=n;
  }
  if(e->line!=line || e->column!=column) return 0;
  *e->output=(point){line-1,character};
 }
 return 1;
}
static int kind(const char* text,int wireFlags)
{
 /* Old IDE decoders accept only their original set of kinds. */
 if(!strcmp(text,"enumValue"))return wireFlags & XIDE_COMPLETION_ENUM_MEMBER_KIND ? 20 : 21;
 if(!strcmp(text,"enumConstructor"))return wireFlags & XIDE_COMPLETION_ENUM_MEMBER_KIND ? 20 : 3;
 if(!strcmp(text,"property"))return wireFlags & XIDE_COMPLETION_PROPERTY_KIND ? 10 : 5;
 return !strcmp(text,"method") ? 2 : !strcmp(text,"function") ? 3 : !strcmp(text,"field") ? 5 : !strcmp(text,"variable") ? 6 : !strcmp(text,"type") ? 7 : !strcmp(text,"constant") ? 21 : 0; }
static int identifier(const char* text,size_t size)
{ for(size_t i=0;i<size;++i) if((unsigned char)text[i]<128 && text[i]!='_' && !isalnum((unsigned char)text[i])) return 0; return !size || !isdigit((unsigned char)text[0]); }
static xvalue* position(point p) { xvalue* v=xrtValueObject(); if(v && put(v,"line",xrtValueInt(p.line)) && put(v,"character",xrtValueInt(p.character))) return v; xrtValueRelease(v); return NULL; }
static xvalue* lspRange(const span* s) { xvalue* v=xrtValueObject(); if(v && put(v,"start",position(s->first)) && put(v,"end",position(s->last))) return v; xrtValueRelease(v); return NULL; }
static bool countWireBytes(xbytesview chunk,void* user)
{
 *(size_t*)user+=chunk.Size;
 return true;
}
static int prepareDeclarationUri(declaration_uri* cached,const char* path)
{
 if(!cached->wire) {
  char* uri=xideLspPathToUri(path,NULL);
  if(uri) {
   xstrview view=sv(uri);
   cached->wire=xrtValueString(view); cached->bytes=view.Size;
   free(uri);
  }
 }
 return cached->wire!=NULL;
}
xvalue* xideSemanticCompletion(const xvalue* query,const xide_semantic_source* sources,const xls_text* const* indexed,
 size_t count,const char* path,int offset,int version,int available,int wireFlags,xide_model_error* error)
{
 int sharedEditRange=wireFlags & XIDE_COMPLETION_SHARED_EDIT_RANGE;
 int64 schema=0,source=0,reportedOffset=0; bool complete=false,checked=true; const xvalue* items=get(query,"items");
 const char *prefix=string(get(query,"prefix")),*reason=string(get(query,"error")); span replacement={0};
 completion_fields* fields=NULL; endpoint* ends=NULL; xvalue *result=NULL,*list=NULL,*replacementWire=NULL; size_t used=0,bytes=0,itemBytes=0;
 declaration_uri declarationUris[COMPLETION_SOURCES]={0};
 xjsonwriteconfig wire;
 if(!sources || !count || count>COMPLETION_SOURCES || !path || !number(get(query,"schema"),&schema,1,1) || !equal(get(query,"scope"),"cursor-query") || !xrtValueGetBool(get(query,"complete"),&complete) || complete!=(available!=0) || !xrtValueGetBool(get(query,"checkedCompilation"),&checked) || checked || !equal(get(query,"offsetEncoding"),"utf-8-after-bom") || !equal(get(query,"columnEncoding"),"unicode-scalar-1-based") || !equal(get(query,"rangeConvention"),"half-open") || !number(get(query,"sourceId"),&source,0,(int64)count) || !number(get(query,"offset"),&reportedOffset,offset,offset) || !items || xrtValueType(items)!=XVALUE_ARRAY || xrtValueCount(items)>4096 || (!available && xrtValueCount(items))) goto invalid;
 if((available && (!prefix || !null(get(query,"error")))) || (!available && (!reason || !*reason || strlen(reason)>1024)) || (!prefix && !null(get(query,"prefix"))) || (prefix && (strlen(prefix)>512 || !identifier(prefix,strlen(prefix))))) goto invalid;
 if(source && (!sources[source-1].path || !xidePathLexicalEqual(path,sources[source-1].path) || !(sources[source-1].kind&1))) goto invalid;
 size_t itemCount=xrtValueCount(items),prefixLength=prefix ? strlen(prefix) : 0;
 fields=itemCount ? calloc(itemCount,sizeof(*fields)) : NULL;
 ends=calloc(itemCount*2+2,sizeof(*ends));
 if((itemCount && !fields) || !ends || !range(get(query,"replacementRange"),(int)source,sources,count,&replacement,ends,&used)) goto invalid;
 if(available || replacement.source) {
  if(!replacement.source || !prefix || replacement.start>offset || replacement.end<offset) goto invalid;
  const char* text=sources[source-1].text;
  size_t size=text ? sourceSize(&sources[source-1],indexed ? indexed[source-1] : NULL) : 0,n=strlen(prefix);
  if(!text || (size_t)replacement.end>size || n!=(size_t)(offset-replacement.start) || memcmp(text+replacement.start,prefix,n) || !identifier(text+replacement.start,(size_t)(replacement.end-replacement.start))) goto invalid;
  if(replacement.start==replacement.end) {
   if(!offset)goto invalid;
#ifdef XLS_COMPILER_XRT
   if(text[offset-1]!='.' && !xideCompletionInsertionAnchor(text,size,(size_t)offset))goto invalid;
#else
   if(text[offset-1]!='.')goto invalid;
#endif
  }
  else {
   unsigned char left=replacement.start ? (unsigned char)text[replacement.start-1] : 0,right=(unsigned char)text[replacement.end];
   if((left && (left>=128 || left=='_' || isalnum(left))) || (right && (right>=128 || right=='_' || isalnum(right)))) goto invalid;
  }
 }
 for(size_t i=0;i<itemCount;++i) {
  const xvalue* row=xrtValueArrayGet(items,i);
  completion_fields* field=&fields[i];
  const char* category=string(get(row,"kind"));
  const xvalue* detail=get(row,"canonicalType");
  int64 selected=0,symbol=0;
  field->wireKind=category ? kind(category,wireFlags) : 0;
  field->symbol=get(row,"symbolId");
  if(!checkedString(get(row,"name"),&field->name) || !field->name.Size || field->name.Size>512 ||
     !identifier(field->name.Data,field->name.Size) || !strncmp(field->name.Data,"__xl6_",6) ||
     strncmp(field->name.Data,prefix,prefixLength) || !field->wireKind ||
     (!null(detail) && (!checkedString(detail,&field->detail) || !field->detail.Size || field->detail.Size>8192)) ||
     !number(field->symbol,&symbol,0,UINT_MAX) || !number(get(row,"selectionSourceId"),&selected,0,(int64)count) ||
     !range(get(row,"selectionRange"),(int)selected,sources,count,&field->selection,ends,&used)) goto invalid;
  size_t n=field->name.Size+1+(field->detail.Size ? field->detail.Size+1 : 0);
  if(n>4u*1024u*1024u-bytes) goto invalid;
  bytes+=n;
 }
 if(!convert(ends,used,sources,indexed)) goto invalid;
 result=xrtValueObject(); list=xrtValueArray(); replacementWire=replacement.source ? lspRange(&replacement) : xrtValueNull();
 if(!result || !list || !replacementWire)goto invalid;
 if(sharedEditRange && itemCount) {
  xvalue* defaults=xrtValueObject();
  int okay=defaults && xrtValueObjectSet(defaults,sv("editRange"),replacementWire) && xrtValueObjectSet(result,sv("itemDefaults"),defaults);
  xrtValueRelease(defaults);if(!okay)goto invalid;
 }
 if(!put(result,"isIncomplete",xrtValueBool(false)) || !xrtValueObjectSet(result,sv("items"),list) || !put(result,"available",xrtValueBool(available!=0)) || !put(result,"version",xrtValueInt(version)) || !put(result,"scope",xrtValueString(sv("cursor-query"))) || !put(result,"checkedCompilation",xrtValueBool(false)) || !put(result,"guardScope",xrtValueString(sv("background-poll"))) || !put(result,"prefix",prefix ? xrtValueString(sv(prefix)) : xrtValueNull()) || !xrtValueObjectSet(result,sv("replacementRange"),replacementWire) || !put(result,"error",reason ? xrtValueString(sv(reason)) : xrtValueNull())) goto invalid;
 size_t envelopeBytes=0;
 xrtJsonWriteConfigInit(&wire);
 wire.MaxOutputBytes=COMPLETION_WIRE_BYTES;
 if(!xrtJsonWrite(result,&wire,countWireBytes,&envelopeBytes)) goto invalid;
 /* Each item has at most two ranges. Allow 224 bytes for both ranges and
    288 for keys, quotes, punctuation, numeric fields and the comma. Only
    label, detail and declaration URI can grow; JSON escapes expand those
    strings by at most six bytes per input byte. */
 size_t bound=itemCount*512;
 int exact=envelopeBytes>COMPLETION_WIRE_RESERVE;
 for(size_t i=0;i<itemCount && !exact;++i) {
  const completion_fields* field=&fields[i];
  size_t strings=(sharedEditRange ? 2u : 3u)*field->name.Size+field->detail.Size,uriBytes=0;
  if(field->selection.source) {
   size_t declaration=(size_t)field->selection.source-1;
   declaration_uri* cached=&declarationUris[declaration];
   if(!prepareDeclarationUri(cached,sources[declaration].path)) goto invalid;
   uriBytes=cached->bytes;
  }
  size_t room=(COMPLETION_WIRE_BYTES-COMPLETION_WIRE_RESERVE-bound)/6;
  if(strings>room || uriBytes>room-strings) exact=1;
  else bound+=6*(strings+uriBytes);
 }
 for(size_t i=0;i<itemCount;++i) {
  const completion_fields* field=&fields[i];
  xvalue *item=xrtValueObject(),*data=xrtValueObject(),*location=NULL,*label=xrtValueString(field->name);
  char order[32]; snprintf(order,sizeof(order),"%04zu",i);
  int okay=item && data && label && xrtValueObjectSet(item,sv("label"),label) &&
   put(item,"kind",xrtValueInt(field->wireKind)) && put(item,"insertTextFormat",xrtValueInt(1)) &&
   xrtValueObjectSet(item,sv("filterText"),label) && put(item,"sortText",xrtValueString(sv(order))) &&
   (!field->detail.Size || put(item,"detail",xrtValueString(field->detail))) &&
   put(data,"symbolId",xrtValueDeepClone(field->symbol));
  if(okay && field->selection.source) {
   size_t declaration=(size_t)field->selection.source-1;
   declaration_uri* cached=&declarationUris[declaration];
   location=xrtValueObject();
   okay=location && prepareDeclarationUri(cached,sources[declaration].path) &&
        xrtValueObjectSet(location,sv("uri"),cached->wire) && put(location,"range",lspRange(&field->selection));
   if(okay) { okay=put(data,"declaration",location); location=NULL; }
  }
  if(okay && !sharedEditRange) {
   xvalue* edit=xrtValueObject();
   okay=edit && xrtValueObjectSet(edit,sv("range"),replacementWire) && xrtValueObjectSet(edit,sv("newText"),label) && xrtValueObjectSet(item,sv("textEdit"),edit);
   xrtValueRelease(edit);
  }
  if(okay) { okay=put(item,"data",data); data=NULL; }
  if(okay && exact) {
   /* Count escaped JSON bytes before retaining the item, including its comma. */
   size_t encodedSize=0,remaining=COMPLETION_WIRE_BYTES-COMPLETION_WIRE_RESERVE-itemBytes;
   if(remaining>1) {
    wire.MaxOutputBytes=remaining-1;
    okay=xrtJsonWrite(item,&wire,countWireBytes,&encodedSize);
   } else okay=0;
   if(okay) itemBytes+=encodedSize+1;
  }
  if(okay) okay=xrtValueArrayAppend(list,item);
  xrtValueRelease(label); xrtValueRelease(location); xrtValueRelease(data); xrtValueRelease(item); if(!okay) goto invalid;
 }
 /* The envelope already includes the array brackets. There is no final comma. */
 if(itemBytes && itemBytes-1>COMPLETION_WIRE_BYTES-envelopeBytes) goto invalid;
 goto done;
invalid:
 xrtValueRelease(result); result=NULL;
 if(error) { error->code=XIDE_MODEL_INVALID; snprintf(error->message,sizeof(error->message),"编译器补全的查询位置、来源、类型或范围无法验证。"); }
done:
 if(count<=COMPLETION_SOURCES)
  for(size_t i=0;i<count;++i) xrtValueRelease(declarationUris[i].wire);
 free(fields); free(ends); xrtValueRelease(replacementWire); xrtValueRelease(list);
 return result;
}
