/* Same-compilation IDs and source ranges, validated against exact inputs.
   Native projection uses bounded coordinate buckets with the complete ordered
   converter as fallback;all scalar columns and UTF16 positions stay verified. */
#include "services/semantic_definition.h"
#include "services/semantic_symbols.h"
#include "protocol/lsp_wire.h"
#include "platform/path.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <limits.h>
#include "analysis/index_kind.h"
#ifdef XLS_COMPILER_XRT
#include "analysis/dispatch.h"
#include "analysis/frontend_internal.h"
#include "analysis/text.h"
#include "services/semantic_implementation.h"
typedef struct native_points native_points;
#endif
#define NODE_LIMIT 65536u
#define DEPTH_LIMIT 256u
#define TYPED_DEFINITION_BYTES (64u*1024u*1024u)
typedef struct point { int line,character; } point;
typedef struct span { int source,startOffset,endOffset; point start,end; } span;
/* Reuse the existing scalar slot; no extra retained per-node storage. */
enum node_operation {NODE_PLAIN,NODE_CALL,NODE_ASSIGN,NODE_INDEX,NODE_GET,NODE_LET};
typedef struct node { unsigned parent,depth,declared,target,typeId,declaredType,referencedType; uint64_t typeAbi; int call,kind,origin,typeSyntax,typeParams,typeConstraint,nameSyntax,genericType,memberSyntax,genericInstantSyntax; char *name,*header,*type; span full,token,selection; } node;
typedef struct declaration { unsigned symbol; size_t node; } declaration;
typedef struct endpoint { int source,offset,line,column; point* output; } endpoint;
#define CURSOR_SELECTION UINT32_C(0x80000000)
typedef struct cursor_row { uint32_t source,sl,sc,el,ec,maximumLine,maximumCharacter,node; } cursor_row;
typedef struct reference_row { uint32_t targetSource,targetStart,targetEnd,source,start,end,node; } reference_row;
struct xide_semantic_definitions { node* nodes; size_t count,declCount,typeCount,sourceCount; declaration *declarations,*typeDeclarations; char** paths; size_t textBytes; xarray cursors,references;int lookupReady;
#ifdef XLS_COMPILER_XRT
 native_points* native;
#endif
};
#ifdef XLS_COMPILER_XRT
static void nativePointsDestroy(native_points* native);
static size_t nativePointsBytes(const xide_semantic_definitions* d);
static node* nativePointNode(xide_semantic_definitions* d,size_t at,node* out);
static int nativePointText(xide_semantic_definitions* d,node* n,char* name,char* header);
static xide_semantic_definitions* nativePointsCreate(const xls_semantic_check* owner,const xide_semantic_source* sources,size_t count,const xide_semantic_definitions* previous,xide_model_error* error);
static xide_point_reuse_work nativePointReuseWork(const xide_semantic_definitions*);
static int typedCapacity(size_t nodes,const xide_semantic_source* sources,size_t count,size_t* coordinateBudget)
{
 /* Coordinate endpoints are released before lookup allocation. Bound the
    larger of those two phases along with the common data and text allowance.
    Borrowed source text and allocator overhead are outside this budget. */
 size_t fixed=sizeof(xide_semantic_definitions)+count*sizeof(char*)+4u*1024u*1024u+8*(sizeof(cursor_row)+sizeof(reference_row));
 const size_t endpoints=6*sizeof(endpoint);
 const size_t lookups=4*sizeof(cursor_row)+2*sizeof(reference_row);
 const size_t per=sizeof(node)+2*sizeof(declaration)+(endpoints>lookups ? endpoints : lookups);
 if(nodes>=CURSOR_SELECTION || nodes+1>(TYPED_DEFINITION_BYTES-fixed)/per) return 0;
 size_t used=fixed+(nodes+1)*per;
 for(size_t i=0;i<count;++i) {
  if(!sources[i].path) return 0;
  size_t size=strlen(sources[i].path)+1;
  if(size>TYPED_DEFINITION_BYTES-used) return 0;
  used+=size;
 }
 *coordinateBudget=TYPED_DEFINITION_BYTES-used;
 if(*coordinateBudget>8u*1024u*1024u)*coordinateBudget=8u*1024u*1024u;
 return 1;
}
static int symbolNativeName(const xls_semantic_index* index,const xls_declaration_fact* fact,xls_index_fact* token);
static int nativeDeclarationName(const xls_semantic_index* index,size_t at,unsigned* ordinal)
{
 *ordinal=0;xls_declaration_fact fact={0};xls_index_fact token={0};
 if(!xlsSemanticIndexDeclarationFact(index,at,&fact))return 0;
 if(!fact.nameNode || !fact.nameRange.known)return 1;
 if(!symbolNativeName(index,&fact,&token))return 0;
 *ordinal=fact.nameNode;return 1;
}
#endif
static int buildLookup(xide_semantic_definitions* d);
static xstrview sv(const char* s) { return (xstrview){s,strlen(s)}; }
static xvalue* get(const xvalue* o,const char* k) { return o && xrtValueType(o)==XVALUE_OBJECT ? xrtValueObjectGet(o,sv(k)) : NULL; }
static const char* string(const xvalue* v) { xstrview s={0}; return v && xrtValueGetString(v,&s) && s.Size<=65535 && !memchr(s.Data,0,s.Size) ? s.Data : NULL; }
static int put(xvalue* o,const char* k,xvalue* v) { return v && xrtValueObjectSetNew(o,sv(k),v); }
static int number(const xvalue* v,int64* n,int64 min,int64 max) { return xrtValueGetInt(v,n) && *n>=min && *n<=max; }
static int equal(const xvalue* v,const char* s) { const char* a=string(v); return a && !strcmp(a,s); }
static char* copy(const char* s) { size_t n=strlen(s)+1; char* p=malloc(n); if(p) memcpy(p,s,n); return p; }
/* Keep only facts copied from verified source or the compiler's type object. */
static char* retain(xide_semantic_definitions* d,const char* text,size_t size,size_t limit)
{ if(size>limit || size+1>4u*1024u*1024u-d->textBytes) return NULL; char* out=malloc(size+1); if(out) { memcpy(out,text,size); out[size]=0; d->textBytes+=size+1; } return out; }
static int abi(const char* text)
{ if(!text || strlen(text)!=16) return 0; for(int i=0;i<16;++i) if(!((text[i]>='0' && text[i]<='9') || (text[i]>='a' && text[i]<='f'))) return 0; return 1; }
static int symbolKind(enum xls_index_point_kind kind)
{
 switch(kind){
 case XLS_INDEX_POINT_FUNC:case XLS_INDEX_POINT_EXPORT_FUNC:return 12;
 case XLS_INDEX_POINT_CLASS:return 5;case XLS_INDEX_POINT_PROTOCOL:return 11;
 case XLS_INDEX_POINT_ENUM:return 10;case XLS_INDEX_POINT_TYPE_ALIAS:case XLS_INDEX_POINT_EXTERN_TYPE_ALIAS:return 26;
 case XLS_INDEX_POINT_UNION:case XLS_INDEX_POINT_C_RECORD:return 23;case XLS_INDEX_POINT_VARIANT:return 22;
 case XLS_INDEX_POINT_VAR_DECL:return 13;case XLS_INDEX_POINT_CONST_DECL:return 14;
 case XLS_INDEX_POINT_FIELD:return 8;
 default:return 0;
 }
}
static int typeKind(const node* n) { return n->kind==5 || n->kind==10 || n->kind==26 || n->kind==23 || n->kind==11; }
static int applyTypeFactsParent(node* n,const node* parent,size_t index,int present,unsigned declared,unsigned referenced,int* metadata)
{
 if(*metadata<0) *metadata=present;
 if(*metadata!=present) return 0;
 if(!present) { n->declaredType=n->declared && typeKind(n) ? n->typeId : 0; n->referencedType=n->typeSyntax ? n->typeId : 0; return 1; }
 if((declared && referenced) || (declared && declared!=n->typeId) || (referenced && referenced!=n->typeId)) return 0;
 n->genericType=n->nameSyntax && parent && parent->typeParams;
 if(declared && !typeKind(n) && !n->genericType) return 0;
 if(n->genericType && n->typeAbi) return 0; /* No runtime ABI for a type parameter. */
 if(referenced && !n->typeSyntax && !(n->nameSyntax && parent && (parent->typeConstraint || (parent->kind==5 && index==(size_t)n->parent)))) return 0;
 n->declaredType=(unsigned)declared; n->referencedType=(unsigned)referenced;
 if(declared && n->genericType) n->kind=26;
 return 1;
}
static int applyTypeFacts(xide_semantic_definitions* d,node* n,size_t index,int present,unsigned declared,unsigned referenced,int* metadata)
{ return applyTypeFactsParent(n,n->parent ? &d->nodes[n->parent-1] : NULL,index,present,declared,referenced,metadata); }
static int typeFacts(xide_semantic_definitions* d,node* n,const xvalue* row,size_t index,int* metadata)
{
 const xvalue *decl=get(row,"declaredTypeId"),*ref=get(row,"referencedTypeId"); int present=decl!=NULL || ref!=NULL; int64 declared=0,referenced=0;
 if(present && (!number(decl,&declared,0,UINT_MAX) || !number(ref,&referenced,0,UINT_MAX))) return 0;
 return applyTypeFacts(d,n,index,present,(unsigned)declared,(unsigned)referenced,metadata);
}
static int retainType(xide_semantic_definitions* d,node* n,const xvalue* row)
{
 int64 id=0,inside=0; const char *outer=string(get(row,"typeAbiId")); const xvalue* t=get(row,"type");
 if(!number(get(row,"typeId"),&id,0,UINT_MAX) || !abi(outer) || !t) return 0;
 n->typeId=(unsigned)id; n->typeAbi=strtoull(outer,NULL,16);
 if(xrtValueType(t)==XVALUE_NULL) return 1;
 const char *origin=string(get(t,"origin")),*hash=string(get(t,"abiId")),*name=string(get(t,"canonical"));
 if(!origin || !hash || !name || !*name || !number(get(t,"id"),&inside,0,UINT_MAX) || !abi(hash)) return 0;
 n->origin=!strcmp(origin,"declaration") ? 1 : !strcmp(origin,"inferred") ? 2 : !strcmp(origin,"syntax") ? 3 : 0;
 if(!n->origin) return 0;
 n->type=retain(d,name,strlen(name),8192); return n->type!=NULL;
}
static int compareEndpoint(const void* a,const void* b) { const endpoint *x=a,*y=b; return x->source!=y->source ? (x->source>y->source)-(x->source<y->source) : (x->offset>y->offset)-(x->offset<y->offset); }
static int compareDeclaration(const void* a,const void* b) { const declaration *x=a,*y=b; return (x->symbol>y->symbol)-(x->symbol<y->symbol); }
static int sameTypeLocation(const node* a,const node* b)
{ return a->typeAbi==b->typeAbi && a->genericType==b->genericType && a->selection.source && a->selection.source==b->selection.source && a->selection.endOffset>a->selection.startOffset && a->selection.startOffset==b->selection.startOffset && a->selection.endOffset==b->selection.endOffset && a->full.source==b->full.source && a->full.startOffset==b->full.startOffset && a->full.endOffset==b->full.endOffset; }
static int captureRange(int source,const xide_semantic_source* sources,size_t count,span* out,endpoint* ends,size_t* used,
 size_t a,size_t b,int sl,int sc,int el,int ec)
{
 if(source<1 || (size_t)source>count || !(sources[source-1].kind&1) || a>INT_MAX || b<a || b>INT_MAX || sl<1 || sc<1 || el<1 || ec<1) return 0;
 out->source=source; out->startOffset=(int)a; out->endOffset=(int)b;
 ends[(*used)++]=(endpoint){source,(int)a,sl,sc,&out->start};
 ends[(*used)++]=(endpoint){source,(int)b,el,ec,&out->end}; return 1;
}
static int range(const xvalue* value,int source,const xide_semantic_source* sources,size_t count,span* out,endpoint* ends,size_t* used)
{
 if(!value) return 0;
 if(xrtValueType(value)==XVALUE_NULL) return 1;
 if(source<1 || (size_t)source>count || !(sources[source-1].kind&1)) return 0;
 int64 a,b,sl,sc,el,ec;
 if(!number(get(value,"startOffset"),&a,0,INT_MAX) || !number(get(value,"endOffset"),&b,a,INT_MAX) || !number(get(value,"startLine"),&sl,1,INT_MAX) || !number(get(value,"startColumn"),&sc,1,INT_MAX) || !number(get(value,"endLine"),&el,1,INT_MAX) || !number(get(value,"endColumn"),&ec,1,INT_MAX)) return 0;
 return captureRange(source,sources,count,out,ends,used,(size_t)a,(size_t)b,(int)sl,(int)sc,(int)el,(int)ec);
}
static void nodeShapeKind(node* n,const node* parentNode,unsigned parent,unsigned declared,unsigned target,enum xls_index_point_kind kind)
{
 n->parent=parent; n->depth=parentNode ? parentNode->depth+1 : 1; n->declared=declared; n->target=target;
 n->call=kind==XLS_INDEX_POINT_CALL ? NODE_CALL : kind==XLS_INDEX_POINT_ASSIGN ? NODE_ASSIGN : kind==XLS_INDEX_POINT_INDEX ? NODE_INDEX : kind==XLS_INDEX_POINT_GET ? NODE_GET : kind==XLS_INDEX_POINT_LET ? NODE_LET : NODE_PLAIN;n->kind=symbolKind(kind);n->typeSyntax=kind==XLS_INDEX_POINT_TYPE;n->nameSyntax=kind==XLS_INDEX_POINT_NAME;n->typeParams=kind==XLS_INDEX_POINT_TYPE_PARAMS;n->typeConstraint=kind==XLS_INDEX_POINT_GENERIC_CONSTRAINT;
 n->memberSyntax=kind==XLS_INDEX_POINT_MEMBER || kind==XLS_INDEX_POINT_SAFE_MEMBER;
 n->genericInstantSyntax=kind==XLS_INDEX_POINT_GENERIC_INSTANT;
}
static void nodeShapeParent(node* n,const node* parentNode,unsigned parent,unsigned declared,unsigned target,const char* kind)
{nodeShapeKind(n,parentNode,parent,declared,target,xlsIndexPointKindParse(kind));}
static void nodeShape(xide_semantic_definitions* d,node* n,unsigned parent,unsigned declared,unsigned target,const char* kind)
{ nodeShapeParent(n,parent ? d->nodes+parent-1 : NULL,parent,declared,target,kind); }
#ifdef XLS_COMPILER_XRT
static int typedRange(xls_index_range r,int source,const xide_semantic_source* sources,size_t count,span* out,endpoint* ends,size_t* used)
{ return !r.known || captureRange(source,sources,count,out,ends,used,r.startOffset,r.endOffset,r.startLine,r.startColumn,r.endLine,r.endColumn); }
static int typedNodeShapeKind(node* n,const xls_index_fact* f,enum xls_index_point_kind kind,size_t at,const node* parent,size_t count,int* metadata)
{
 if(f->id!=at+1 || f->parent>at || f->source>count || f->selectionSource>count ||
    (f->declaredSymbol && f->declaredSymbol!=f->symbol) || !f->kind || !*f->kind || strlen(f->kind)>64 || f->typeOrigin<0 || f->typeOrigin>3)return 0;
 if(kind<0 || kind>=XLS_INDEX_POINT_KIND_COUNT)return 0;
 nodeShapeKind(n,parent,f->parent,f->declaredSymbol,f->targetSymbol,kind);
 n->typeId=f->typeId;n->typeAbi=f->typeAbi;n->origin=f->typeOrigin;
 if(f->typeOrigin ? !f->canonical || !*f->canonical || strlen(f->canonical)>8192 : f->canonical!=NULL)return 0;
 return n->depth<=DEPTH_LIMIT && applyTypeFactsParent(n,parent,at,1,f->declaredType,f->referencedType,metadata);
}
static int typedNodeShape(node* n,const xls_index_fact* f,size_t at,const node* parent,size_t count,int* metadata)
{return typedNodeShapeKind(n,f,xlsIndexPointKindParse(f->kind),at,parent,count,metadata);}
static int typedNode(xide_semantic_definitions* d,node* n,const xls_semantic_index* index,size_t at,
 const xide_semantic_source* sources,size_t count,endpoint* ends,size_t* used,int* metadata)
{
 xls_index_fact f;
 if(!xlsSemanticIndexFact(index,at,&f) || f.parent>at || !typedNodeShape(n,&f,at,f.parent ? d->nodes+f.parent-1 : NULL,count,metadata))return 0;
 if(f.typeOrigin && !(n->type=retain(d,f.canonical,strlen(f.canonical),8192)))return 0;
 return
  typedRange(f.range,(int)f.source,sources,count,&n->full,ends,used) &&
  typedRange(f.tokenRange,(int)f.source,sources,count,&n->token,ends,used) &&
  typedRange(f.selectionRange,(int)f.selectionSource,sources,count,&n->selection,ends,used);
}
#endif
#include "services/semantic_coordinate_dense.inc"
#include "services/semantic_coordinate_sorted.inc"
int xideSemanticRangesToLsp(const xide_semantic_source* sources,size_t count,xide_semantic_range_query* queries,size_t used)
{
 if(!sources || !count || count>512 || (used && !queries) || used>65536) return 0;
 span* spans=calloc(used+1,sizeof(*spans)); endpoint* ends=calloc(used*2+1,sizeof(*ends));
 int okay=spans && ends; size_t endpoints=0;
 for(size_t i=0;okay && i<count;++i) okay=sources[i].text && (sources[i].utf16Prefix==0 || sources[i].utf16Prefix==1);
 for(size_t i=0;okay && i<used;++i) okay=queries[i].range && xrtValueType(queries[i].range)==XVALUE_OBJECT && range(queries[i].range,queries[i].sourceId,sources,count,&spans[i],ends,&endpoints);
 if(okay) okay=convert(ends,endpoints,sources);
 for(size_t i=0;okay && i<used;++i) {
  queries[i].start=(xide_lsp_position){.line=spans[i].start.line,.character=spans[i].start.character};
  queries[i].end=(xide_lsp_position){.line=spans[i].end.line,.character=spans[i].end.character};
 }
 free(spans);free(ends);return okay;
}
void xideSemanticDefinitionsDestroy(xide_semantic_definitions* d)
{
 if(!d)return;
#ifdef XLS_COMPILER_XRT
 nativePointsDestroy(d->native);
#endif
 if(d->lookupReady&1)xrtArrayUnit(&d->cursors);
 if(d->lookupReady&2)xrtArrayUnit(&d->references);
 if(d->paths)for(size_t i=0;i<d->sourceCount;++i)free(d->paths[i]);
 free(d->paths);
 if(d->nodes)for(size_t i=0;i<d->count;++i){free(d->nodes[i].name);free(d->nodes[i].header);free(d->nodes[i].type);}
 free(d->declarations);free(d->typeDeclarations);free(d->nodes);free(d);
}
static int nodeTextSlices(const node* n,const xide_semantic_source* sources,xstrview* name,xstrview* header)
{
 *name=*header=(xstrview){0};
 if(!n->selection.source || n->selection.endOffset<=n->selection.startOffset)return 1;
 const char* text=sources[n->selection.source-1].text;
 *name=(xstrview){text+n->selection.startOffset,(size_t)(n->selection.endOffset-n->selection.startOffset)};
 if(name->Size>512)return 0;
 if(n->full.source==n->selection.source){
  if(n->selection.startOffset<n->full.startOffset || n->selection.endOffset>n->full.endOffset)return 0;
  size_t start=(size_t)n->full.startOffset,end=start,limit=(size_t)n->full.endOffset;
  while(end<limit && text[end]!='\r' && text[end]!='\n' && end-start<2048)++end;
  while(end>start && ((unsigned char)text[end]&0xc0)==0x80)--end;
  *header=(xstrview){text+start,end-start};
 }
 return 1;
}
static xide_semantic_definitions* definitionsCreate(const xvalue* index,
#ifdef XLS_COMPILER_XRT
 const xls_semantic_index* typed,
#endif
 const xide_semantic_source* sources,size_t count,xide_model_error* error)
{
 int64 schema=0; bool complete=false; const xvalue* rows=get(index,"nodes");
 if(!sources || !count || count>512) goto invalid;
 size_t nodeCount=0,coordinateBudget=0;
#ifdef XLS_COMPILER_XRT
 if(typed) nodeCount=xlsSemanticIndexCount(typed);
 else
#endif
 {
  if(!number(get(index,"schema"),&schema,1,1) || !equal(get(index,"scope"),"checked-compilation") || !xrtValueGetBool(get(index,"complete"),&complete) || !complete || !equal(get(index,"offsetEncoding"),"utf-8-after-bom") || !equal(get(index,"columnEncoding"),"unicode-scalar-1-based") || !equal(get(index,"rangeConvention"),"half-open") || !rows || xrtValueType(rows)!=XVALUE_ARRAY) goto invalid;
  nodeCount=xrtValueCount(rows);
 }
#ifdef XLS_COMPILER_XRT
 if(typed) { if(!typedCapacity(nodeCount,sources,count,&coordinateBudget)) goto invalid; }
 else
#endif
 if(nodeCount>NODE_LIMIT) goto invalid;
 xide_semantic_definitions* d=calloc(1,sizeof(*d)); endpoint* ends=NULL;
 if(!d) goto invalid;
 d->count=nodeCount; d->sourceCount=count; d->paths=calloc(count,sizeof(*d->paths)); d->nodes=calloc(d->count+1,sizeof(*d->nodes)); d->declarations=calloc(d->count+1,sizeof(*d->declarations)); d->typeDeclarations=calloc(d->count+1,sizeof(*d->typeDeclarations)); ends=calloc(d->count*6+1,sizeof(*ends));
 int okay=d->paths && d->nodes && d->declarations && d->typeDeclarations && ends; size_t used=0; int typeMetadata=-1;
 for(size_t i=0;okay && i<count;++i) okay=sources[i].path && sources[i].text && (sources[i].utf16Prefix==0 || sources[i].utf16Prefix==1) && (d->paths[i]=copy(sources[i].path))!=NULL;
 for(size_t i=0;okay && i<d->count;++i) {
  node* n=&d->nodes[i];
#ifdef XLS_COMPILER_XRT
  if(typed) okay=typedNode(d,n,typed,i,sources,count,ends,&used,&typeMetadata);
  else
#endif
  {
  const xvalue* v=xrtValueArrayGet(rows,i); int64 id,parent,source,selected,declared,symbol,target,operatorId; const char* kind=string(get(v,"kind"));
  okay=kind && *kind && strlen(kind)<=64 && number(get(v,"id"),&id,(int64)i+1,(int64)i+1) && number(get(v,"parent"),&parent,0,(int64)i) && number(get(v,"sourceId"),&source,0,(int64)count) && number(get(v,"selectionSourceId"),&selected,0,(int64)count) && number(get(v,"declaredSymbolId"),&declared,0,UINT_MAX) && number(get(v,"symbolId"),&symbol,0,UINT_MAX) && number(get(v,"targetSymbolId"),&target,0,UINT_MAX) && number(get(v,"compoundOperatorSymbolId"),&operatorId,0,UINT_MAX) && (!declared || declared==symbol);
  if(!okay) break;
  nodeShape(d,n,(unsigned)parent,(unsigned)declared,(unsigned)target,kind);
  okay=n->depth<=DEPTH_LIMIT && retainType(d,n,v) && typeFacts(d,n,v,i,&typeMetadata) && range(get(v,"range"),(int)source,sources,count,&n->full,ends,&used) && range(get(v,"tokenRange"),(int)source,sources,count,&n->token,ends,&used) && range(get(v,"selectionRange"),(int)selected,sources,count,&n->selection,ends,&used);
  }
  if(okay && n->token.source && n->full.source) okay=n->token.startOffset>=n->full.startOffset && n->token.endOffset<=n->full.endOffset;
  if(okay && n->declared) d->declarations[d->declCount++]=(declaration){n->declared,i};
  if(okay && n->declaredType) d->typeDeclarations[d->typeCount++]=(declaration){n->declaredType,i};
 }
 if(okay){int fast=coordinateBudget ? convertDense(ends,used,sources,count,coordinateBudget) : -1;okay=fast<0 ? convert(ends,used,sources) : fast;}
 free(ends);
 /* Complete source selections for checked callable declarations whose shared
    serializer only supplied a token/name child. Executable IDs remain intact. */
 for(size_t i=0;okay && i<d->count;++i){
  node* n=d->nodes+i;if(n->selection.source || (!n->declared && !n->declaredType))continue;
  unsigned name=0;
#ifdef XLS_COMPILER_XRT
  if(typed){if(!nativeDeclarationName(typed,i,&name)){okay=0;break;}}
  else
#endif
  {
   const xvalue* row=xrtValueArrayGet(rows,i);xls_declaration_shape shape=xlsDeclarationShapeFromText(string(get(row,"kind")));
   if(shape.name==XLS_DECL_NAME_TOKEN)name=(unsigned)i+1;
   else if(shape.name==XLS_DECL_NAME_CHILD && i+1<d->count && d->nodes[i+1].parent==i+1 && d->nodes[i+1].nameSyntax)name=(unsigned)i+2;
  }
  if(name){if(name>d->count){okay=0;break;}n->selection=d->nodes[name-1].token;}
 }
 for(size_t i=0;okay && i<d->count;++i) {
  node* n=&d->nodes[i];
  xstrview name,header;okay=nodeTextSlices(n,sources,&name,&header);
  if(okay && name.Data)okay=(n->name=retain(d,name.Data,name.Size,512))!=NULL;
  if(okay && header.Data)okay=(n->header=retain(d,header.Data,header.Size,2048))!=NULL;
 }
 if(okay) {
  qsort(d->declarations,d->declCount,sizeof(*d->declarations),compareDeclaration);
  for(size_t i=1;i<d->declCount;++i) if(d->declarations[i-1].symbol==d->declarations[i].symbol) { okay=0; break; }
  /* TypeId and SymbolId are separate compilation-local domains. Keep an
     ambiguous type identity non-navigable without losing ordinary symbols. */
  qsort(d->typeDeclarations,d->typeCount,sizeof(*d->typeDeclarations),compareDeclaration);
  size_t unique=0;
  for(size_t i=0;i<d->typeCount;) {
   size_t end=i+1; while(end<d->typeCount && d->typeDeclarations[end].symbol==d->typeDeclarations[i].symbol) ++end;
   declaration item=d->typeDeclarations[i];
   /* Monomorphized copies may retain the same original type declaration.
      Collapse only an exactly verified source target and matching identity. */
   for(size_t j=i+1;j<end;++j) if(!sameTypeLocation(&d->nodes[item.node],&d->nodes[d->typeDeclarations[j].node])) { item.node=SIZE_MAX; break; }
   d->typeDeclarations[unique++]=item; i=end;
  }
  d->typeCount=unique;
 }
 if(okay) okay=buildLookup(d);
 if(okay) return d;
 xideSemanticDefinitionsDestroy(d);
invalid:
 if(error) { error->code=XIDE_MODEL_INVALID; snprintf(error->message,sizeof(error->message),"编译器语义索引的身份、来源或范围无法验证。"); } return NULL;
}
xide_semantic_definitions* xideSemanticDefinitionsCreate(const xvalue* index,const xide_semantic_source* sources,size_t count,xide_model_error* error)
{ return definitionsCreate(index,
#ifdef XLS_COMPILER_XRT
 NULL,
#endif
 sources,count,error); }
static size_t navigationBytes(const xide_semantic_definitions* d)
{
#ifdef XLS_COMPILER_XRT
 if(d->native)return nativePointsBytes(d);
#endif
 size_t bytes=sizeof(*d)+d->sourceCount*sizeof(char*)+(d->count+1)*(sizeof(node)+2*sizeof(declaration))+d->textBytes;
 for(size_t i=0;i<d->sourceCount;++i)bytes+=strlen(d->paths[i])+1;
 return bytes+d->cursors.Capacity*sizeof(cursor_row)+d->references.Capacity*sizeof(reference_row);
}
#ifdef XLS_COMPILER_XRT
xide_semantic_definitions* xideSemanticDefinitionsCreateTyped(const xls_semantic_index* index,const xide_semantic_source* sources,size_t count,xide_model_error* error)
{ return definitionsCreate(NULL,index,sources,count,error); }
static void destroyNavigation(void* value){xideSemanticDefinitionsDestroy(value);}
static int navigationAppend(xstrbuf* key,const void* data,size_t bytes)
{return key->Size<=XLS_PROJECTION_KEY_BYTES && bytes<=XLS_PROJECTION_KEY_BYTES-key->Size && xrtStrBufAppend(key,(xstrview){data,bytes});}
/* Render only already validated immutable source metadata. */
static int navigationOwnedKey(const xide_semantic_source* sources,size_t count,xstrbuf* key,int wanted)
{
 const uint64_t version[]={UINT64_C(0x786c734e617601),count};int okay=wanted && navigationAppend(key,version,sizeof(version));
 for(size_t i=0;i<count;++i){
  if(okay){size_t bytes=strlen(sources[i].path);uint64_t fields[]={bytes,(unsigned)sources[i].kind,(unsigned)sources[i].utf16Prefix};okay=navigationAppend(key,fields,sizeof(fields)) && navigationAppend(key,sources[i].path,bytes);}
 }
 return okay ? 1 : 0;
}
/* -1:mismatch,0:optional key declined,1:full key. Validate every source before
 * optional key allocation;failure never accepts different bytes/positions. */
static int navigationKey(xls_semantic_check* check,const xide_semantic_source* sources,size_t count,xstrbuf* key,int wanted)
{
 xls_inputs inputs;if(!check || !sources || !count || count>512 || !xlsSemanticCheckInputs(check,&inputs) || inputs.sources!=count)return -1;
 for(size_t i=0;i<count;++i){
  xls_input_source row;if(!xlsSemanticCheckSource(check,i,&row) || !row.path || !row.text || !sources[i].path || !sources[i].text || sources[i].kind!=row.kind || (sources[i].utf16Prefix!=0 && sources[i].utf16Prefix!=1) || (strcmp(row.path,sources[i].path) && !xidePathLexicalEqual(row.path,sources[i].path)))return -1;
  if(row.text!=sources[i].text && (strlen(sources[i].text)!=row.size || memcmp(row.text,sources[i].text,row.size)))return -1;
 }
 return navigationOwnedKey(sources,count,key,wanted);
}
struct xide_navigation_snapshot {
 xatomic32 references;
 xls_semantic_check* owner;xls_projection_store* cache;uint64_t revision;int bound;
 xide_semantic_definitions* points;xls_projection* pointLease;xide_navigation_work pointWork;
 size_t count,bytes;xide_semantic_source sources[];
};
typedef struct navigation_admission {xls_semantic_check* owner;xls_projection_store* cache;uint64_t revision;int active;} navigation_admission;
static _Thread_local navigation_admission activeNavigationAdmission;
void xideSemanticNavigationDestroy(xide_navigation_snapshot* snapshot)
{
 if(!snapshot || xrtAtomic32FetchSub(&snapshot->references,1,XMEMORY_ACQ_REL)!=1)return;
 xideSemanticDefinitionsReleaseTyped(snapshot->points,snapshot->pointLease);
 for(size_t i=0;i<snapshot->count;++i)xrtFree((void*)snapshot->sources[i].path);
 xlsSemanticCheckDestroy(snapshot->owner);xrtFree(snapshot);
}
xide_navigation_snapshot* xideSemanticNavigationRetain(xide_navigation_snapshot* snapshot)
{if(snapshot)xrtAtomic32FetchAdd(&snapshot->references,1,XMEMORY_RELAXED);return snapshot;}
xide_navigation_snapshot* xideSemanticNavigationCapture(xls_semantic_check* check,
 const xide_semantic_source* sources,size_t count,xide_model_error* error)
{
 xstrbuf unused={0};
 const xls_semantic_index* index=xlsSemanticCheckTypedIndex(check);
 if(!index || navigationKey(check,sources,count,&unused,0)<0){
  if(error){error->code=XIDE_MODEL_INVALID;snprintf(error->message,sizeof(error->message),"Deferred navigation sources do not match their checked owner.");}
  return NULL;
 }
 /* Keep the original projection capacity boundary. Its existing rejection
  * still runs through the eager fallback;do not advertise an unavailable
  * navigation view merely because small deferred metadata would fit. */
 size_t coordinateBudget=0;
 if(!typedCapacity(xlsSemanticIndexCount(index),sources,count,&coordinateBudget))return NULL;
 size_t bytes=sizeof(xide_navigation_snapshot)+count*sizeof(xide_semantic_source);
 if(bytes>XLS_PROJECTION_KEY_BYTES)return NULL;
 for(size_t i=0;i<count;++i){size_t n=strlen(sources[i].path);if(n>=XLS_PROJECTION_KEY_BYTES-bytes)return NULL;bytes+=n+1;}
 xide_navigation_snapshot* snapshot=xrtCalloc(1,sizeof(*snapshot)+count*sizeof(*sources));if(!snapshot)return NULL;
 xrtAtomic32Init(&snapshot->references,1);
 snapshot->owner=xlsSemanticCheckRetain(check);snapshot->count=count;snapshot->bytes=bytes;
 for(size_t i=0;i<count;++i){
  xls_input_source row;
  if(!xlsSemanticCheckSource(check,i,&row)){
   if(error){error->code=XIDE_MODEL_INVALID;snprintf(error->message,sizeof(error->message),"Deferred navigation owner became invalid during capture.");}
   xideSemanticNavigationDestroy(snapshot);return NULL;
  }
  char* path=xrtStrDup(sources[i].path);
  if(!path){xideSemanticNavigationDestroy(snapshot);return NULL;}
  snapshot->sources[i]=(xide_semantic_source){path,row.text,sources[i].kind,sources[i].utf16Prefix};
 }
 return snapshot;
}
size_t xideSemanticNavigationBytes(const xide_navigation_snapshot* snapshot)
{return snapshot ? snapshot->bytes : 0;}
void xideSemanticNavigationBind(xide_navigation_snapshot* snapshot,xls_projection_store* cache)
{if(snapshot){snapshot->cache=cache;snapshot->revision=xlsProjectionRetireOther(cache,snapshot->owner);snapshot->bound=1;}}
static int preparePoints(xide_navigation_snapshot* snapshot,xls_projection_store* cache,int publish,const xide_semantic_definitions* previous,xide_model_error* error)
{
 xide_model_error local;
 if(!error)error=&local;
 *error=(xide_model_error){0};
 if(!snapshot)return 0;
 if(snapshot->points){if(xideSemanticNavigationPointsReady(snapshot))return 1;if(error){error->code=XIDE_MODEL_INVALID;snprintf(error->message,sizeof(error->message),"Point navigation owner is invalid.");}return -1;}
 /* Capture validated and independently owns this opaque source array. Its
  * text still belongs to the retained immutable check;do not redo allocating
  * path normalization while rendering a key for already verified metadata. */
 if(!xlsSemanticCheckTypedIndex(snapshot->owner)){if(error){error->code=XIDE_MODEL_INVALID;snprintf(error->message,sizeof(error->message),"Point navigation owner is invalid.");}return -1;}
 xstrbuf key={0};int valid=navigationOwnedKey(snapshot->sources,snapshot->count,&key,1);
 const uint64_t domain=UINT64_C(0x706f696e747301);
 int keyed=valid && navigationAppend(&key,&domain,sizeof(domain));
 xls_projection* lease=keyed ? xlsProjectionAcquire(cache,snapshot->owner,key.Data,key.Size) : NULL;
 xide_semantic_definitions* d=lease ? xlsProjectionValue(lease) : nativePointsCreate(snapshot->owner,snapshot->sources,snapshot->count,previous,error);
 if(d){
  snapshot->pointWork=(xide_navigation_work){.built=lease==NULL,.hit=lease!=NULL,.bytes=navigationBytes(d)};
  if(!lease && keyed && publish){lease=xlsProjectionCreate(snapshot->owner,key.Data,key.Size,d,navigationBytes(d),destroyNavigation);if(lease){lease=xlsProjectionPublishAt(cache,lease,snapshot->revision);d=xlsProjectionValue(lease);}}
  if(!xlsSemanticCheckTypedIndex(snapshot->owner)){
   xideSemanticDefinitionsReleaseTyped(d,lease);d=NULL;
   if(error){error->code=XIDE_MODEL_INVALID;snprintf(error->message,sizeof(error->message),"Point navigation owner became invalid during preparation.");}
  }else{snapshot->points=d;snapshot->pointLease=lease;}
 }
 xrtStrBufFree(&key);return d ? 1 : error && error->code ? -1 : 0;
}
int xideSemanticNavigationBindAndPreparePoints(xide_navigation_snapshot* snapshot,xls_projection_store* cache,xide_model_error* error)
{
 xls_projection* old=NULL;
 if(snapshot){
  xstrbuf key={0};int ready=navigationOwnedKey(snapshot->sources,snapshot->count,&key,1);
  const uint64_t domain=UINT64_C(0x706f696e747301);
  if(ready && navigationAppend(&key,&domain,sizeof(domain)))old=xlsProjectionAcquirePrevious(cache,snapshot->owner,key.Data,key.Size);
  xrtStrBufFree(&key);xideSemanticNavigationBind(snapshot,cache);
 }
 int result=preparePoints(snapshot,cache,1,old ? xlsProjectionValue(old) : NULL,error);
 xlsProjectionRelease(old);return result;
}
xide_point_reuse_work xideSemanticNavigationPointReuseWork(const xide_navigation_snapshot* snapshot)
{return snapshot && xideSemanticNavigationPointsReady(snapshot) ? nativePointReuseWork(snapshot->points) : (xide_point_reuse_work){0};}
int xideSemanticNavigationPreparePoints(xide_navigation_snapshot* snapshot,xide_model_error* error)
{return preparePoints(snapshot,snapshot && snapshot->bound ? snapshot->cache : NULL,1,NULL,error);}
int xideSemanticNavigationPrepareTransientPoints(xide_navigation_snapshot* snapshot,xls_projection_store* cache,xide_model_error* error)
{return preparePoints(snapshot,cache,0,NULL,error);}
int xideSemanticNavigationPointsReady(const xide_navigation_snapshot* snapshot)
{return snapshot && snapshot->points && xlsSemanticCheckTypedIndex(snapshot->owner)!=NULL;}
xide_navigation_work xideSemanticNavigationPointWork(const xide_navigation_snapshot* snapshot)
{return snapshot ? snapshot->pointWork : (xide_navigation_work){0};}
xvalue* xideSemanticNavigationPointDefinition(const xide_navigation_snapshot* snapshot,const char* path,int line,int character)
{return xideSemanticNavigationPointsReady(snapshot) ? xideSemanticDefinition(snapshot->points,path,line,character) : NULL;}
xvalue* xideSemanticNavigationPointTypeDefinition(const xide_navigation_snapshot* snapshot,const char* path,int line,int character)
{return xideSemanticNavigationPointsReady(snapshot) ? xideSemanticTypeDefinition(snapshot->points,xlsSemanticCheckTypedIndex(snapshot->owner),path,line,character) : NULL;}
xvalue* xideSemanticNavigationPointImplementations(const xide_navigation_snapshot* snapshot,const char* path,int line,int character)
{return xideSemanticNavigationPointsReady(snapshot) ? xideSemanticImplementations(snapshot->points,snapshot->owner,path,line,character) : NULL;}
xvalue* xideSemanticNavigationPointHover(const xide_navigation_snapshot* snapshot,const char* path,int line,int character)
{return xideSemanticNavigationPointsReady(snapshot) ? xideSemanticHover(snapshot->points,path,line,character) : NULL;}
xide_semantic_definitions* xideSemanticNavigationResolve(const xide_navigation_snapshot* snapshot,
 xls_projection_store* cache,xls_projection** lease,xide_navigation_work* work,xide_model_error* error)
{
 if(!snapshot){if(lease)*lease=NULL;if(work)*work=(xide_navigation_work){0};return NULL;}
 if(!snapshot->bound)return xideSemanticDefinitionsAcquireTyped(cache,snapshot->owner,snapshot->sources,snapshot->count,lease,work,error);
 if(cache!=snapshot->cache)cache=NULL;
 navigation_admission previous=activeNavigationAdmission;
 activeNavigationAdmission=(navigation_admission){snapshot->owner,cache,snapshot->revision,1};
 xide_semantic_definitions* result=xideSemanticDefinitionsAcquireTyped(cache,snapshot->owner,snapshot->sources,snapshot->count,lease,work,error);
 activeNavigationAdmission=previous;return result;
}
xide_semantic_definitions* xideSemanticDefinitionsAcquireTyped(xls_projection_store* cache,
 xls_semantic_check* check,const xide_semantic_source* sources,size_t count,xls_projection** lease,xide_navigation_work* work,xide_model_error* error)
{
 if(lease)*lease=NULL;
 if(work)*work=(xide_navigation_work){0};
 xstrbuf key={0};
 int ready=navigationKey(check,sources,count,&key,cache && lease);
 if(ready<0){if(error){error->code=XIDE_MODEL_INVALID;snprintf(error->message,sizeof(error->message),"Native navigation sources do not match their checked owner.");}xrtStrBufFree(&key);return NULL;}
 xls_projection* p=ready ? xlsProjectionAcquire(cache,check,key.Data,key.Size) : NULL;
 xide_semantic_definitions* d=p ? xlsProjectionValue(p) : xideSemanticDefinitionsCreateTyped(xlsSemanticCheckTypedIndex(check),sources,count,error);
 if(!d){xrtStrBufFree(&key);return NULL;}
 if(work){work->built=p==NULL;work->hit=p!=NULL;work->bytes=navigationBytes(d);}
 if(!p && ready){p=xlsProjectionCreate(check,key.Data,key.Size,d,navigationBytes(d),destroyNavigation);if(p){
  const navigation_admission* admission=&activeNavigationAdmission;
  p=admission->active && admission->owner==check && admission->cache==cache ? xlsProjectionPublishAt(cache,p,admission->revision) : xlsProjectionPublish(cache,p);d=xlsProjectionValue(p);
 }}
 if(lease)*lease=p;
 if(work)work->bytes=navigationBytes(d);
 xrtStrBufFree(&key);return d;
}
void xideSemanticDefinitionsReleaseTyped(xide_semantic_definitions* d,xls_projection* lease)
{if(lease)xlsProjectionRelease(lease);else xideSemanticDefinitionsDestroy(d);}
#endif
static int comparePoint(point a,point b) { return a.line!=b.line ? (a.line>b.line)-(a.line<b.line) : (a.character>b.character)-(a.character<b.character); }
static node* readNode(xide_semantic_definitions* d,size_t at,node* scratch)
{
#ifdef XLS_COMPILER_XRT
 if(d->native)return nativePointNode(d,at,scratch);
#else
 (void)scratch;
#endif
 return at<d->count ? d->nodes+at : NULL;
}
static int contains(const span* s,int source,point p) { return s->source==source && comparePoint(s->start,p)<=0 && comparePoint(p,s->end)<0; }
static xvalue* position(point p) { xvalue* v=xrtValueObject(); if(v && put(v,"line",xrtValueInt(p.line)) && put(v,"character",xrtValueInt(p.character))) return v; xrtValueRelease(v); return NULL; }
static int sourceFor(xide_semantic_definitions* d,const char* path)
{ if(d && path) for(size_t i=0;i<d->sourceCount;++i) if(!strcmp(path,d->paths[i]) || xidePathLexicalEqual(path,d->paths[i])) return (int)i+1; return 0; }
static size_t typeDeclaration(xide_semantic_definitions* d,unsigned id,uint64_t abiId)
{
 if(!id)return SIZE_MAX;
 declaration key={id,0};const declaration* match=bsearch(&key,d->typeDeclarations,d->typeCount,sizeof(*d->typeDeclarations),compareDeclaration);
 if(!match || match->node==SIZE_MAX)return SIZE_MAX;
 node scratch={0};const node* declared=readNode(d,match->node,&scratch);
 return declared && declared->typeAbi==abiId && (abiId || declared->genericType) ? match->node : SIZE_MAX;
}
static size_t resolveDeclaration(xide_semantic_definitions* d,size_t chosen,int source,point p)
{
 node selected={0};node* n=readNode(d,chosen,&selected);if(!n)return SIZE_MAX;unsigned target=n->target ? n->target : n->declared;
 /* The native checker records an explicit specialization's origin on its
    GENERIC_INSTANT wrapper. Its first child alone spells that target; type
    arguments keep their own bindings. No inferred-type or spelling lookup. */
 size_t generic=SIZE_MAX;
 /* A call's first child is its callee. Only the callee's terminal token uses
    the resolved overload; arguments and a member receiver keep their IDs. */
 size_t child=chosen,property=n->memberSyntax ? chosen : SIZE_MAX;
 for(unsigned parent=n->parent;parent;) {
  node callBuffer={0},calleeBuffer={0};node* call=readNode(d,parent-1,&callBuffer);node* callee=readNode(d,child,&calleeBuffer);if(!call || !callee)return SIZE_MAX;
  if(child==chosen && n->nameSyntax && chosen==(size_t)parent && call->genericInstantSyntax && call->target && call->full.source==source && n->token.source==source){target=call->target;generic=parent-1;}
  /* The checker records an indexed GET on INDEX, and a write-only LET on
     ASSIGN rather than its MEMBER child. Follow only that original target,
     along the member/first-index/first-assignment path. Receivers, index
     arguments, RHS names and outer member chains never inherit this binding.
     A compound operation's already bound getter keeps its original meaning. */
  if(property==child && child==(size_t)parent && (call->call==NODE_INDEX || call->call==NODE_ASSIGN) && call->full.source==source && n->token.source==source){
   if(!target && call->target){declaration k={call->target,0};const declaration* r=bsearch(&k,d->declarations,d->declCount,sizeof(*d->declarations),compareDeclaration);node scratch={0};const node* declared=r && r->node!=SIZE_MAX ? readNode(d,r->node,&scratch) : NULL;
    if(declared && declared->call==(call->call==NODE_INDEX ? NODE_GET : NODE_LET))target=call->target;
   }
   property=call->call==NODE_INDEX ? (size_t)parent-1 : SIZE_MAX;
  }else property=SIZE_MAX;
  if(call->call==NODE_CALL && call->target && child==(size_t)parent && callee->full.source==source && n->token.source==source &&
     (n->token.endOffset==callee->full.endOffset || child==generic)) {
   /* Constructing a generic class still spells its class, not "create".
      Generic functions use the call's final selected overload. */
   declaration originKey={target,0};declaration* origin=generic!=SIZE_MAX ? bsearch(&originKey,d->declarations,d->declCount,sizeof(*d->declarations),compareDeclaration) : NULL;
   node originBuffer={0};node* originNode=origin && origin->node!=SIZE_MAX ? readNode(d,origin->node,&originBuffer) : NULL;
   if(child!=generic || !originNode || !typeKind(originNode))target=call->target;
   break;
  }
  child=(size_t)parent-1;parent=call->parent;
 }
 if(!target) for(unsigned parent=n->parent;parent;) { node buffer={0};node* a=readNode(d,parent-1,&buffer);if(!a)return SIZE_MAX;if(a->declared && contains(&a->selection,source,p)) { target=a->declared; break; }parent=a->parent; }
 declaration key={target,0}; declaration* found=target ? bsearch(&key,d->declarations,d->declCount,sizeof(*d->declarations),compareDeclaration) : NULL;
 /* Explicit type facts can also name a checked base or constraint NAME.
    A variable's inferred type never redirects its SymbolId. Only a proven
    generic declaration can match ABI zero: its TypeId is compilation-local. */
 if(!target)return typeDeclaration(d,n->referencedType ? n->referencedType : n->declaredType,n->typeAbi);
 return found ? found->node : SIZE_MAX;
}
typedef struct cursor_search {xide_semantic_definitions* definitions;point position;int source,width;size_t chosen,visited;} cursor_search;
static void searchCursorTree(cursor_search* search,size_t lo,size_t hi)
{
 if(lo==hi)return;
 xide_semantic_definitions* d=search->definitions;size_t mid=lo+(hi-lo)/2;const cursor_row* r=(const cursor_row*)d->cursors.Data+mid;++search->visited;
 if(comparePoint((point){(int)r->maximumLine,(int)r->maximumCharacter},search->position)<=0)return;
 searchCursorTree(search,lo,mid);
 if(comparePoint((point){(int)r->sl,(int)r->sc},search->position)<=0) {
  size_t i=r->node&~CURSOR_SELECTION;node buffer={0};node* n=readNode(d,i,&buffer);if(!n)return;const span* s=r->node&CURSOR_SELECTION ? &n->selection : &n->token;
  int suppressed=!(r->node&CURSOR_SELECTION) && (n->declared || n->declaredType) && contains(&n->selection,search->source,search->position);
  if(!suppressed && contains(s,search->source,search->position)) {int width=s->endOffset-s->startOffset;size_t chosen=search->chosen;
   node previous={0};node* prior=chosen==SIZE_MAX ? NULL : readNode(d,chosen,&previous);
   if(width<search->width || (width==search->width && (!prior || n->depth>prior->depth || (n->depth==prior->depth && i<chosen)))) {search->chosen=i;search->width=width;}
  }
  searchCursorTree(search,mid+1,hi);
 }
}
static size_t selectCursor(xide_semantic_definitions* d,int source,int line,int character,size_t* visited)
{
 const cursor_row* rows=(const cursor_row*)d->cursors.Data;size_t lo=0,hi=d->cursors.Count;
 while(lo<hi) {size_t mid=lo+(hi-lo)/2;if(rows[mid].source<(unsigned)source)lo=mid+1;else hi=mid;}
 size_t first=lo;hi=d->cursors.Count;
 while(lo<hi) {size_t mid=lo+(hi-lo)/2;if(rows[mid].source<=(unsigned)source)lo=mid+1;else hi=mid;}
 point p={line,character};cursor_search search={d,p,source,INT_MAX,SIZE_MAX,0};searchCursorTree(&search,first,lo);size_t chosen=search.chosen;
 if(visited)*visited=search.visited;
 return chosen;
}
static size_t selectNodeIndexed(xide_semantic_definitions* d,int source,int line,int character,size_t* decl,size_t* visited)
{
 size_t chosen=selectCursor(d,source,line,character,visited);
 *decl=chosen==SIZE_MAX ? SIZE_MAX : resolveDeclaration(d,chosen,source,(point){line,character});return chosen;
}
static size_t selectNode(xide_semantic_definitions* d,int source,int line,int character,size_t* decl)
{ return selectNodeIndexed(d,source,line,character,decl,NULL); }
static xvalue* wireRange(const span* s)
{ xvalue* r=xrtValueObject(); if(r && put(r,"start",position(s->start)) && put(r,"end",position(s->end))) return r; xrtValueRelease(r); return NULL; }
static xvalue* declarationLocation(xide_semantic_definitions* d,size_t decl)
{
 node buffer={0};node* declarationNode=decl==SIZE_MAX ? NULL : readNode(d,decl,&buffer);
 if(!declarationNode || !declarationNode->selection.source) return xrtValueNull();
 span* s=&declarationNode->selection; char* uri=xideLspPathToUri(d->paths[s->source-1],NULL); xvalue* out=xrtValueObject();
 int okay=uri && out && put(out,"range",wireRange(s)) && put(out,"uri",xrtValueString(sv(uri)));
 free(uri); if(!okay) { xrtValueRelease(out); return NULL; } return out;
}
xvalue* xideSemanticDefinition(xide_semantic_definitions* d,const char* path,int line,int character)
{
 int source=sourceFor(d,path); if(!source || line<0 || character<0) return NULL;
 size_t decl=SIZE_MAX; selectNode(d,source,line,character,&decl);
 return declarationLocation(d,decl);
}
#ifdef XLS_COMPILER_XRT
static int typeFactDeclaration(xide_semantic_definitions* d,const xls_semantic_index* index,size_t at,size_t* decl)
{
 *decl=SIZE_MAX;
 if(at==SIZE_MAX)return 1;
 xls_index_point_fact selected={0};
 if(!xlsSemanticIndexPointFact(index,at,&selected))return 0;
 xls_index_fact fact=selected.fact;
 /* A declared field can carry its type on its first syntax child instead
  * of an inferred or declared type object on the field itself. */
 if(!fact.typeId && !fact.typeObjectId && selected.kind==XLS_INDEX_POINT_FIELD &&
    xlsSemanticIndexPointFact(index,at+1,&selected) && selected.fact.parent==fact.id && selected.fact.referencedType)
    fact=selected.fact;
 *decl=typeDeclaration(d,fact.typeId,fact.typeAbi);
 if(*decl==SIZE_MAX)*decl=typeDeclaration(d,fact.typeObjectId,fact.typeObjectAbi);
 return 1;
}
xvalue* xideSemanticTypeDefinition(xide_semantic_definitions* d,const xls_semantic_index* index,const char* path,int line,int character)
{
 int source=sourceFor(d,path);
 if(!source || line<0 || character<0 || !index || xlsSemanticIndexCount(index)!=d->count)return NULL;
 size_t decl,at=selectCursor(d,source,line,character,NULL);
 return typeFactDeclaration(d,index,at,&decl) ? declarationLocation(d,decl) : NULL;
}

static size_t implementationSymbol(const xide_semantic_definitions* d,uint32_t symbol)
{
 declaration key={symbol,0};
 const declaration* item=symbol ? bsearch(&key,d->declarations,d->declCount,sizeof(key),compareDeclaration) : NULL;
 return item ? item->node : SIZE_MAX;
}

static size_t implementationType(xide_semantic_definitions* d,const XL6_IrModule* ir,XL6_IrNodeId id,XL6_IrTypeId type)
{
 if(id && id<=ir->nodeCount){
  size_t found=implementationSymbol(d,ir->nodes[id-1].symbol);
  if(found!=SIZE_MAX)return found;
 }
 const XL6_IrType* bound=xl6IrTypeGet(&ir->types,type);
 return bound ? typeDeclaration(d,bound->sourceTypeId,bound->abiId) : SIZE_MAX;
}

static int addImplementation(xarray* matches,size_t target)
{return target==SIZE_MAX || xrtArrayAppend(matches,&target,1);}

typedef struct implementation_class {
 XL6_IrNodeId id,base;
 size_t location;
 int state;
} implementation_class;

static int implementationClassOrder(const void* a,const void* b)
{
 XL6_IrNodeId left=((const implementation_class*)a)->id,right=((const implementation_class*)b)->id;
 return (left>right)-(left<right);
}

static implementation_class* implementationBase(implementation_class* rows,size_t count,XL6_IrNodeId id)
{
 implementation_class key={.id=id};
 return id ? bsearch(&key,rows,count,sizeof(key),implementationClassOrder) : NULL;
}

static implementation_class* implementationClasses(xide_semantic_definitions* d,const XL6_IrModule* ir,
 size_t selected,XL6_IrNodeId anchor)
{
 size_t count=ir->classLayoutCount;
 if(!count || count>SIZE_MAX/sizeof(implementation_class))return NULL;
 implementation_class* rows=xrtCalloc(count,sizeof(*rows));
 if(!rows)return NULL;
 for(size_t i=0;i<count;++i){
  const XL6_IrClassLayout* layout=ir->classLayouts+i;
  size_t location=anchor ? SIZE_MAX : implementationType(d,ir,layout->declaration,layout->type);
  int selectedChain=anchor ? layout->declaration==anchor || layout->baseDeclaration==anchor :
   location==selected || implementationType(d,ir,layout->baseDeclaration,0)==selected;
  rows[i]=(implementation_class){layout->declaration,layout->baseDeclaration,location,selectedChain};
 }
 qsort(rows,count,sizeof(*rows),implementationClassOrder);
 /* Resolve each chain once. A negative mark belongs to the current walk;
  * it also bounds a malformed cyclic edge without recursing on the stack. */
 for(size_t i=0;i<count;++i){
  implementation_class* next=rows+i;
  while(next && !next->state){
   next->state=-1;
   next=implementationBase(rows,count,next->base);
  }
  int state=next && next->state==1 ? 1 : 2;
  for(next=rows+i;next && next->state==-1;next=implementationBase(rows,count,next->base))next->state=state;
 }
 return rows;
}

static int overridingImplementations(xide_semantic_definitions* d,const XL6_IrModule* ir,
 size_t slot,XL6_IrNodeId anchor,xarray* matches)
{
 implementation_class* rows=implementationClasses(d,ir,SIZE_MAX,anchor);
 if(!rows)return 0;
 int okay=1;
 for(size_t i=0;i<ir->classDispatchImplCount && okay;++i){
  const XL6_IrClassDispatchImpl* impl=ir->classDispatchImpls+i;
  if(impl->slot!=slot)continue;
  const implementation_class* owner=implementationBase(rows,ir->classLayoutCount,impl->ownerDeclaration);
  if(owner && owner->state==1)okay=addImplementation(matches,implementationSymbol(d,impl->implementationSymbol));
 }
 xrtFree(rows);
 return okay;
}

static int implementationNodeOrder(const void* a,const void* b)
{
 size_t left=*(const size_t*)a,right=*(const size_t*)b;
 return (left>right)-(left<right);
}

static XL6_IrNodeId implementationOwner(const XL6_IrModule* ir,XL6_IrNodeId id)
{
 while(id && id<=ir->nodeCount){
  const XL6_IrNode* node=ir->nodes+id-1;
  if(node->kind==XL6_IR_NODE_TYPE_DECL && node->sourceKind==XL6_AST_CLASS)return id;
  if(node->parent>=id)return 0;
  id=node->parent;
 }
 return 0;
}

xvalue* xideSemanticImplementations(xide_semantic_definitions* d,const xls_semantic_check* check,const char* path,int line,int character)
{
 int source=sourceFor(d,path);
 const XL6_IrModule* ir=xlsSemanticCheckIr(check);
 if(!source || !ir || line<0 || character<0)return NULL;
 size_t at=SIZE_MAX;
 selectNode(d,source,line,character,&at);
 node scratch={0},*selected=at==SIZE_MAX ? NULL : readNode(d,at,&scratch);
 if(!selected || (selected->kind!=5 && selected->kind!=11 && selected->kind!=12))return xrtValueNull();

 xarray matches={0};
 if(!xrtArrayInit(&matches,sizeof(size_t)))return NULL;
 int okay=1,concrete=0;
 if(selected->kind==5){
  if(ir->classLayoutCount){
   implementation_class* rows=implementationClasses(d,ir,at,0);
   okay=rows!=NULL;
   for(size_t i=0;i<ir->classLayoutCount && okay;++i)
    if(rows[i].state==1 && rows[i].location!=at)okay=addImplementation(&matches,rows[i].location);
   xrtFree(rows);
  }
 }else if(selected->kind==11){
  for(size_t i=0;i<ir->protocolDispatchImplCount && okay;++i){
   const XL6_IrProtocolDispatchImpl* row=ir->protocolDispatchImpls+i;
   if(row->slot>=ir->protocolDispatchSlotCount){okay=0;break;}
   const XL6_IrProtocolDispatchSlot* slot=ir->protocolDispatchSlots+row->slot;
   if(implementationType(d,ir,slot->protocolDeclaration,slot->protocolType)==at)
    okay=addImplementation(&matches,implementationType(d,ir,row->ownerDeclaration,row->ownerType));
  }
 }else{
  xls_dispatch_info info;
  size_t overrideSlot=SIZE_MAX;
  XL6_IrNodeId owner=0;
  okay=xlsSemanticCheckDispatchInfo(check,&info);
  for(size_t i=0;okay && i<info.classes+info.protocols;++i){
   xls_dispatch_relation relation;
   okay=xlsSemanticCheckDispatchRelation(check,i,&relation);
   if(okay && relation.implementation==selected->declared){
    concrete=1;
    if(i<info.classes && overrideSlot==SIZE_MAX){
     overrideSlot=relation.slot;
     owner=implementationOwner(ir,ir->classDispatchImpls[i].implementationDeclaration);
    }
   }
   if(okay && relation.declaration==selected->declared)
    okay=addImplementation(&matches,implementationSymbol(d,relation.implementation));
  }
  if(okay && !matches.Count && owner)okay=overridingImplementations(d,ir,overrideSlot,owner,&matches);
  if(okay && concrete && !matches.Count)okay=addImplementation(&matches,at);
 }
 xvalue* result=NULL;
 if(okay && matches.Count){
  size_t* targets=(size_t*)matches.Data;
  qsort(targets,matches.Count,sizeof(*targets),implementationNodeOrder);
  result=xrtValueArray();
  for(size_t i=0;result && i<matches.Count;++i){
   if(i && targets[i-1]==targets[i])continue;
   xvalue* location=declarationLocation(d,targets[i]);
   okay=location && (xrtValueType(location)==XVALUE_NULL || xrtValueArrayAppend(result,location));
   xrtValueRelease(location);
   if(!okay){xrtValueRelease(result);result=NULL;}
  }
 }else if(okay)result=xrtValueNull();
 xrtArrayUnit(&matches);
 return result;
}
#endif
static int sameSelection(const span* a,const span* b)
{ return a->source && a->source==b->source && a->startOffset==b->startOffset && a->endOffset==b->endOffset && a->endOffset>a->startOffset; }
static const span* occurrence(const node* n,int source,point p,int atCursor)
{
 if((n->declared || n->declaredType) && n->selection.source==source && (!atCursor || contains(&n->selection,source,p))) return &n->selection;
 if((n->nameSyntax || n->typeSyntax || n->memberSyntax) && n->token.source==source && (!atCursor || contains(&n->token,source,p))) return &n->token;
 return NULL;
}
static int unsignedOrder(uint32_t a,uint32_t b) {return (a>b)-(a<b);}
static int compareCursor(const void* a,const void* b)
{
 const cursor_row *x=a,*y=b;int c=unsignedOrder(x->source,y->source);if(!c)c=unsignedOrder(x->sl,y->sl);if(!c)c=unsignedOrder(x->sc,y->sc);return c ? c : unsignedOrder(x->node,y->node);
}
static int compareReference(const void* a,const void* b)
{
 const reference_row *x=a,*y=b;int c=unsignedOrder(x->targetSource,y->targetSource);
 if(!c)c=unsignedOrder(x->targetStart,y->targetStart);
 if(!c)c=unsignedOrder(x->targetEnd,y->targetEnd);
 if(!c)c=unsignedOrder(x->source,y->source);
 if(!c)c=unsignedOrder(x->start,y->start);
 if(!c)c=unsignedOrder(x->end,y->end);
 return c ? c : unsignedOrder(x->node,y->node);
}
static int appendCursor(xide_semantic_definitions* d,const span* s,uint32_t index)
{
 if(!s->source || s->endOffset<=s->startOffset)return 1;
 cursor_row r={(uint32_t)s->source,(uint32_t)s->start.line,(uint32_t)s->start.character,(uint32_t)s->end.line,(uint32_t)s->end.character,0,0,index};
 return xrtArrayAppend(&d->cursors,&r,1);
}
/* An implicit balanced interval tree per source. A long enclosing span must
   not turn point lookup into a backwards scan through unrelated short tokens. */
static point buildCursorTree(cursor_row* rows,size_t lo,size_t hi)
{
 size_t mid=lo+(hi-lo)/2;cursor_row* r=rows+mid;point maximum={(int)r->el,(int)r->ec};
 if(lo<mid) {point left=buildCursorTree(rows,lo,mid);if(comparePoint(left,maximum)>0)maximum=left;}
 if(mid+1<hi) {point right=buildCursorTree(rows,mid+1,hi);if(comparePoint(right,maximum)>0)maximum=right;}
 r->maximumLine=(uint32_t)maximum.line;r->maximumCharacter=(uint32_t)maximum.character;return maximum;
}
static int buildLookup(xide_semantic_definitions* d)
{
 if(!xrtArrayInit(&d->cursors,sizeof(cursor_row)))return 0;
 d->lookupReady=1;if(!xrtArrayInit(&d->references,sizeof(reference_row)))return 0;
 d->lookupReady=3;
 if(!xrtArrayReserve(&d->cursors,d->count*2) || !xrtArrayReserve(&d->references,d->count))return 0;
 /* Bundled XRT uses geometric reserve with a minimum8-slot allocation.
    Account for that fixed allowance,including very small dependency roots. */
 if(d->cursors.Capacity>d->count*4+8 || d->references.Capacity>d->count*2+8)return 0;
 for(size_t i=0;i<d->count;++i) {
  node* n=d->nodes+i;
  int hasSelection=n->declared || n->declaredType;
  if(!appendCursor(d,&n->token,(uint32_t)i|(hasSelection && sameSelection(&n->selection,&n->token) ? CURSOR_SELECTION : 0)))return 0;
  if(hasSelection && !sameSelection(&n->selection,&n->token) && !appendCursor(d,&n->selection,(uint32_t)i|CURSOR_SELECTION))return 0;
 }
 if(!xrtArraySort(&d->cursors,compareCursor))return 0;
 cursor_row* cursors=(cursor_row*)d->cursors.Data;
 for(size_t i=0;i<d->cursors.Count;) {size_t end=i+1;while(end<d->cursors.Count && cursors[end].source==cursors[i].source)++end;buildCursorTree(cursors,i,end);i=end;}
 for(size_t i=0;i<d->count;++i) {
  const node* n=d->nodes+i;int atSource=(n->declared || n->declaredType) && n->selection.source ? n->selection.source : n->token.source;
  const span* at=occurrence(n,atSource,(point){0},0);if(!at || !at->source || at->endOffset<=at->startOffset)continue;
  size_t resolved=resolveDeclaration(d,i,at->source,at->start);if(resolved==SIZE_MAX)continue;
  const span* target=&d->nodes[resolved].selection;if(!target->source || target->endOffset<=target->startOffset)continue;
  reference_row r={(uint32_t)target->source,(uint32_t)target->startOffset,(uint32_t)target->endOffset,(uint32_t)at->source,(uint32_t)at->startOffset,(uint32_t)at->endOffset,(uint32_t)i};
  if(!xrtArrayAppend(&d->references,&r,1))return 0;
 }
 if(!xrtArraySort(&d->references,compareReference))return 0;
 reference_row* rows=(reference_row*)d->references.Data;size_t used=0;
 for(size_t i=0;i<d->references.Count;++i) {
  reference_row r=rows[i];
  if(used) {reference_row previous=rows[used-1];previous.node=r.node;if(!compareReference(&previous,&r))continue;}
  rows[used++]=r;
 }
 return xrtArrayResize(&d->references,used);
}
static int referenceTargetOrder(const reference_row* r,const span* target,int source)
{
 int c=unsignedOrder(r->targetSource,(uint32_t)target->source);
 if(!c)c=unsignedOrder(r->targetStart,(uint32_t)target->startOffset);
 if(!c)c=unsignedOrder(r->targetEnd,(uint32_t)target->endOffset);
 if(!c && source)c=unsignedOrder(r->source,(uint32_t)source);
 return c;
}
static int referenceOccurrenceOrder(const reference_row* r,const span* target)
{
 int c=unsignedOrder(r->source,(uint32_t)target->source);if(!c)c=unsignedOrder(r->start,(uint32_t)target->startOffset);return c ? c : unsignedOrder(r->end,(uint32_t)target->endOffset);
}
static int referenceView(xide_semantic_definitions* d,int source,int line,int character,int includeDeclaration,int onlySource,xide_semantic_reference_view* view)
{
 *view=(xide_semantic_reference_view){d,0,0,SIZE_MAX};
 size_t decl=SIZE_MAX,chosen=selectNode(d,source,line,character,&decl);
 if(chosen==SIZE_MAX || decl==SIZE_MAX || !occurrence(d->nodes+chosen,source,(point){line,character},1))return 1;
 const span* target=&d->nodes[decl].selection;if(!target->source || target->endOffset<=target->startOffset)return 1;
 const reference_row* rows=(const reference_row*)d->references.Data;size_t lo=0,hi=d->references.Count;
 while(lo<hi) {size_t mid=lo+(hi-lo)/2;if(referenceTargetOrder(rows+mid,target,onlySource)<0)lo=mid+1;else hi=mid;}
 size_t first=lo;hi=d->references.Count;
 while(lo<hi) {size_t mid=lo+(hi-lo)/2;if(referenceTargetOrder(rows+mid,target,onlySource)<=0)lo=mid+1;else hi=mid;}
 size_t last=lo;view->first=first;view->count=last-first;
 if(!includeDeclaration) {
  lo=first;hi=last;while(lo<hi) {size_t mid=lo+(hi-lo)/2;if(referenceOccurrenceOrder(rows+mid,target)<0)lo=mid+1;else hi=mid;}
  if(lo<last && !referenceOccurrenceOrder(rows+lo,target)) {view->excluded=lo-first;--view->count;}
 }
 return 1;
}
int xideSemanticReferences(xide_semantic_definitions* d,const char* path,int line,int character,int includeDeclaration,xide_semantic_reference_view* view)
{
 if(view)*view=(xide_semantic_reference_view){0};
 int source=sourceFor(d,path);if(!view || !source || line<0 || character<0 || (includeDeclaration!=0 && includeDeclaration!=1))return 0;
 return referenceView(d,source,line,character,includeDeclaration,0,view);
}
int xideSemanticReferenceAt(const xide_semantic_reference_view* view,size_t index,xide_semantic_reference* out)
{
 if(out)*out=(xide_semantic_reference){0};
 if(!view || !out || !view->definitions || index>=view->count)return 0;
 const xide_semantic_definitions* d=view->definitions;
 if(view->first>d->references.Count || view->count>d->references.Count-view->first || (view->excluded!=SIZE_MAX && (view->excluded>view->count || view->count==d->references.Count-view->first)))return 0;
 size_t at=view->first+index+(view->excluded!=SIZE_MAX && index>=view->excluded);
 const reference_row* r=(const reference_row*)d->references.Data+at;const span* s=occurrence(d->nodes+r->node,(int)r->source,(point){0},0);
 if(!s || !s->source || s->startOffset!=(int)r->start || s->endOffset!=(int)r->end)return 0;
 *out=(xide_semantic_reference){d->paths[r->source-1],{.line=s->start.line,.character=s->start.character,.offset=s->startOffset},{.line=s->end.line,.character=s->end.character,.offset=s->endOffset},r->source==r->targetSource && r->start==r->targetStart && r->end==r->targetEnd};return 1;
}
xvalue* xideSemanticDocumentHighlights(xide_semantic_definitions* d,const char* path,int line,int character)
{
 int source=sourceFor(d,path);if(!source || line<0 || character<0) return NULL;
 xide_semantic_reference_view view={0};if(!referenceView(d,source,line,character,1,source,&view))return NULL;
 xvalue* out=xrtValueArray();if(!out)return NULL;int okay=1;const reference_row* rows=(const reference_row*)d->references.Data;
 for(size_t i=0;okay && i<view.count;++i) {
  const reference_row* r=rows+view.first+i;const span* s=occurrence(d->nodes+r->node,source,(point){0},0);
  xvalue* value=xrtValueObject();okay=value && put(value,"range",wireRange(s)) && put(value,"kind",xrtValueInt(1));
  if(okay) { okay=xrtValueArrayAppendNew(out,value);value=NULL; } xrtValueRelease(value);
 }
 if(!okay) { xrtValueRelease(out);return NULL; }return out;
}
xvalue* xideSemanticHover(xide_semantic_definitions* d,const char* path,int line,int character)
{
 int source=sourceFor(d,path); if(!source || line<0 || character<0) return NULL;
 size_t decl=SIZE_MAX,chosen=selectNode(d,source,line,character,&decl); if(chosen==SIZE_MAX) return xrtValueNull();
 node selected={0},declarationBuffer={0};node *n=readNode(d,chosen,&selected),*a=decl==SIZE_MAX ? NULL : readNode(d,decl,&declarationBuffer);if(!n)return NULL;
 /* Function scope-name IDs and callable IDs are distinct; use the actual
    enclosing declaration header when hovering its source name. */
 node ownerBuffer={0};
 if(a && !a->kind) for(unsigned parent=a->parent;parent;) { node* owner=readNode(d,parent-1,&ownerBuffer);if(!owner)return NULL;if(owner->kind==12 && contains(&owner->selection,source,(point){line,character})) { a=owner; break; }parent=owner->parent; }
#ifdef XLS_COMPILER_XRT
 char selectedName[513],selectedHeader[2049],declaredName[513],declaredHeader[2049];
 if(d->native && (!nativePointText(d,n,selectedName,selectedHeader) || (a && !nativePointText(d,a,declaredName,declaredHeader))))return NULL;
#endif
 const char *type=n->type ? n->type : a ? a->type : NULL,*header=a ? a->header : n->header;
 int origin=n->type ? n->origin : a ? a->origin : 0;
 if(!type && !header) return xrtValueNull();
 char text[12500]; int length=snprintf(text,sizeof(text),"%s%s%s%s%s",header ? header : "",header && type ? "\n" : "",type ? (origin==2 ? "类型（推导）：" : origin==1 ? "类型（声明）：" : "类型（语法）：") : "",type ? type : "",a && a->name && !header ? a->name : "");
 if(length<0 || (size_t)length>=sizeof(text)) return NULL;
 span* r=contains(&n->selection,source,(point){line,character}) ? &n->selection : &n->token;
 xvalue *out=xrtValueObject(),*content=xrtValueObject(); int okay=out && content && put(content,"kind",xrtValueString(sv("plaintext"))) && put(content,"value",xrtValueString(sv(text)));
 if(okay) { okay=put(out,"contents",content); content=NULL; } if(okay) okay=put(out,"range",wireRange(r));
 xrtValueRelease(content); if(!okay) { xrtValueRelease(out); return NULL; } return out;
}
/* Standard DocumentSymbol hierarchy, in original source order. Locals and
   parameters are excluded; generated declarations without a source name are
   omitted. Name-node scope IDs never duplicate a function declaration. */
xvalue* xideSemanticDocumentSymbolsForClient(xide_semantic_definitions* d,const char* path,const char* uri)
{
 int source=sourceFor(d,path); if(!source) return NULL;
 /* Flat locations repeat the document URI. Bound their worst-case escaped
    JSON charge before copying text; retain room in the 8 MiB wire envelope.
    Six bytes per input byte covers every JSON string escape, with 512 bytes
    per row for keys, integer positions and punctuation. */
 const size_t wireBudget=7u*1024u*1024u;size_t wireBytes=0,uriBytes=uri ? strlen(uri) : 0;
 if(uri && uriBytes>wireBudget/6u)return NULL;
 xvalue *out=xrtValueArray(),**items=calloc(d->count+1,sizeof(*items)); int okay=out && items; size_t count=0;
 for(size_t i=0;okay && i<d->count;++i) {
  node* n=&d->nodes[i]; if(!n->kind || !n->name || n->full.source!=source || n->selection.source!=source) continue;
  size_t parent=SIZE_MAX; int inFunction=0;
  for(unsigned p=n->parent;p;p=d->nodes[p-1].parent) { node* a=&d->nodes[p-1]; if(a->kind==12) inFunction=1; if(parent==SIZE_MAX && items[p-1]) parent=p-1; }
  if(inFunction || ++count>4096) { if(count>4096) okay=0; continue; }
  if(uri){
   size_t textBytes=uriBytes+strlen(n->name)+(parent==SIZE_MAX ? 0 : strlen(d->nodes[parent].name));
   if(textBytes>(wireBudget-512u)/6u){okay=0;break;}
   size_t charge=512u+textBytes*6u;if(charge>wireBudget-wireBytes){okay=0;break;}wireBytes+=charge;
  }
  xvalue *v=xrtValueObject(),*children=NULL; int kind=n->kind;
  if(kind==12 && parent!=SIZE_MAX && d->nodes[parent].kind==5) kind=6;
  okay=v && put(v,"name",xrtValueString(sv(n->name))) && put(v,"kind",xrtValueInt(kind));
  if(okay && uri) {
   xvalue* location=xrtValueObject();
   okay=location && put(location,"uri",xrtValueString(sv(uri))) && put(location,"range",wireRange(&n->full));
   if(okay){okay=put(v,"location",location);location=NULL;}xrtValueRelease(location);
   if(okay && parent!=SIZE_MAX)okay=put(v,"containerName",xrtValueString(sv(d->nodes[parent].name)));
  } else if(okay) {
   children=xrtValueArray();
   okay=children && put(v,"range",wireRange(&n->full)) && put(v,"selectionRange",wireRange(&n->selection));
   if(okay && n->header)okay=put(v,"detail",xrtValueString(sv(n->header)));
   if(okay){okay=put(v,"children",children);children=NULL;}
  }
  if(okay && parent!=SIZE_MAX) { span *a=&d->nodes[parent].full; okay=n->full.startOffset>=a->startOffset && n->full.endOffset<=a->endOffset; }
  if(okay) { items[i]=v; okay=xrtValueArrayAppendNew(uri || parent==SIZE_MAX ? out : get(items[parent],"children"),v); v=NULL; }
  xrtValueRelease(v); xrtValueRelease(children);
 }
 free(items); if(!okay) { xrtValueRelease(out); return NULL; } return out;
}
xvalue* xideSemanticDocumentSymbols(xide_semantic_definitions* d,const char* path)
{return xideSemanticDocumentSymbolsForClient(d,path,NULL);}
#ifdef XLS_COMPILER_XRT
#include "services/semantic_reference_shard.inc"
#include "services/semantic_call_graph.inc"
#include "services/semantic_type_graph.inc"
#include "services/semantic_binding_check.inc"
#include "services/semantic_native_points.inc"
#endif
#include "services/semantic_symbols.inc"
