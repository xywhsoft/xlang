#include "analysis/index_segments.h"
typedef struct native_function_points {
 xls_index_segment info;
 size_t declFirst,declCount,typeFirst,typeCount,cursorFirst,cursorCount,nameCharge;
 size_t proofStart; xls_position proofStartPosition,proofEndPosition;
 unsigned short parentShape;int ready,borrowed;
} native_function_points;
typedef struct native_function_key {uintptr_t identity;size_t slot;} native_function_key;
typedef struct native_reuse {const struct native_points* previous;xarray keys;size_t proofBytes;} native_reuse;
typedef struct native_point_text {xls_text* text;size_t bom;} native_point_text;
/* Immutable point-query lookup over the original checked index. Only cursor
 * and declaration lookups are retained: no node,canonical,name,header or
 * reference copies. Validation still visits every original fact/range and
 * charges the original text admission before publishing this optional view. */
struct native_points {
 const xls_semantic_index* index;
 xide_semantic_source* sources;native_point_text* texts;uint16_t* shapes;
 size_t sourcesCount,nodesCount;
 native_function_points* functions;size_t functionCount,functionCapacity;
 cursor_row* cachedCursors;declaration *cachedDeclarations,*cachedTypes;
 size_t cachedCursorCount,cachedDeclarationCount,cachedTypeCount;
 xide_point_reuse_work reuse;

};
typedef struct native_spans {span full,token,selection;} native_spans;
/* Native facts omit the file BOM. Retained editor text includes it. Keep
 * point and proof coordinates relative to the same stripped bytes. */
static size_t nativeTextSize(const native_point_text* entry)
{return xlsTextSize(entry->text)-entry->bom;}
static const char* nativeTextData(const native_point_text* entry)
{return xlsTextData(entry->text)+entry->bom;}
static inline int nativeTextPosition(const native_point_text* entry,size_t offset,xls_position* result)
{
 if(offset>SIZE_MAX-entry->bom || !xlsTextPosition(entry->text,offset+entry->bom,result))return 0;
 if(entry->bom && !result->line)--result->character;
 return 1;
}
static int nativeTextLineStart(const native_point_text* entry,size_t line,size_t* offset)
{
 if(!line){*offset=0;return 1;}
 if(!xlsTextOffset(entry->text,(xls_position){line,0},offset))return 0;
 *offset-=entry->bom;return 1;
}
static void nativePointsDestroy(native_points* p)
{
 if(!p)return;
 if(p->texts)for(size_t i=0;i<p->sourcesCount;++i)xlsTextRelease(p->texts[i].text);
 free(p->functions);free(p->cachedCursors);free(p->cachedDeclarations);free(p->cachedTypes);
 xrtFree(p->texts);xrtFree(p->sources);xrtFree(p->shapes);xrtFree(p);
}
static size_t nativePointsBytes(const xide_semantic_definitions* d)
{
 const native_points* p=d->native;
 size_t bytes=sizeof(*d)+sizeof(*p)+p->sourcesCount*(sizeof(char*)+sizeof(xide_semantic_source)+sizeof(native_point_text))+
  (p->nodesCount+1)*sizeof(uint16_t)+(d->count+1)*2*sizeof(declaration)+d->cursors.Capacity*sizeof(cursor_row);
 for(size_t i=0;i<p->sourcesCount;++i)bytes+=strlen(d->paths[i])+1+xlsTextStorageBytes(p->texts[i].text);
 bytes+=p->functionCapacity*sizeof(*p->functions)+p->cachedCursorCount*sizeof(cursor_row)+
  (p->cachedDeclarationCount+p->cachedTypeCount)*sizeof(declaration);
 return bytes;
}
static xide_point_reuse_work nativePointReuseWork(const xide_semantic_definitions* d)
{return d && d->native ? d->native->reuse : (xide_point_reuse_work){0};}
static int nativeShape(xide_semantic_definitions* d,size_t at,xls_index_fact* f,node* n)
{
 native_points* p=d->native;node parent={0};int metadata=1;xls_index_point_fact point;
 if(!xlsSemanticIndexPointFact(p->index,at,&point) || point.fact.parent>at)return 0;
 *f=point.fact;
 if(f->parent){
  unsigned bits=p->shapes[f->parent-1];parent.depth=bits&511u;
  parent.typeParams=(bits&512u)!=0;parent.typeConstraint=(bits&1024u)!=0;parent.kind=bits&2048u ? 5 : 0;
 }
 return typedNodeShapeKind(n,f,point.kind,at,f->parent ? &parent : NULL,p->sourcesCount,&metadata);
}
static int nativePointRange(xide_semantic_definitions* d,xls_index_range r,unsigned source,span* out)
{
 if(!r.known)return 1;
 native_points* p=d->native;xls_position a,b;
 if(!source || source>p->sourcesCount || !nativeTextPosition(&p->texts[source-1],r.startOffset,&a) || !nativeTextPosition(&p->texts[source-1],r.endOffset,&b) ||
    a.line>INT_MAX || b.line>INT_MAX || a.character>INT_MAX-1 || b.character>INT_MAX-1)return 0;
 int prefix=p->sources[source-1].utf16Prefix;
 *out=(span){(int)source,(int)r.startOffset,(int)r.endOffset,{(int)a.line,(int)a.character+(!a.line ? prefix : 0)},{(int)b.line,(int)b.character+(!b.line ? prefix : 0)}};return 1;
}
static node* nativePointNode(xide_semantic_definitions* d,size_t at,node* out)
{
 if(at>=d->count)return NULL;
 *out=(node){0};xls_index_fact f;
 if(!nativeShape(d,at,&f,out) || !nativePointRange(d,f.range,f.source,&out->full) ||
    !nativePointRange(d,f.tokenRange,f.source,&out->token) || !nativePointRange(d,f.selectionRange,f.selectionSource,&out->selection))return NULL;
 if(!out->selection.source && (out->declared || out->declaredType)){
  unsigned ordinal=0;xls_index_fact token={0};
  if(!nativeDeclarationName(d->native->index,at,&ordinal))return NULL;
  if(ordinal && (!xlsSemanticIndexFact(d->native->index,(size_t)ordinal-1,&token) || !nativePointRange(d,token.tokenRange,token.source,&out->selection)))return NULL;
 }
 out->type=(char*)f.canonical;return out;
}
static int nativePointText(xide_semantic_definitions* d,node* n,char* name,char* header)
{
 xstrview a,b;if(!nodeTextSlices(n,d->native->sources,&a,&b))return 0;
 if(a.Data){memcpy(name,a.Data,a.Size);name[a.Size]=0;n->name=name;}
 if(b.Data){memcpy(header,b.Data,b.Size);header[b.Size]=0;n->header=header;}
 return 1;
}
static int nativeTextCharge(size_t* bytes,size_t length,size_t limit)
{
 if(length>limit || length+1>4u*1024u*1024u-*bytes)return 0;
 *bytes+=length+1;return 1;
}
#include "services/semantic_point_functions.inc"
static xide_semantic_definitions* nativePointsCreate(const xls_semantic_check* owner,const xide_semantic_source* sources,size_t count,const xide_semantic_definitions* previous,xide_model_error* error)
{
 const xls_semantic_index* index=xlsSemanticCheckTypedIndex(owner);
 size_t nodes=xlsSemanticIndexCount(index),budget=0,used=0,textCharge=0;
 if(!index || !typedCapacity(nodes,sources,count,&budget))return NULL;
 xide_semantic_definitions* d=calloc(1,sizeof(*d));native_spans* spans=NULL;endpoint* ends=NULL;unsigned char* selections=NULL;int invalid=0;native_reuse reuse={0};
 if(!d)return NULL;
 d->native=xrtCalloc(1,sizeof(*d->native));if(!d->native)goto done;
 native_points* p=d->native;p->index=index;p->sourcesCount=count;p->nodesCount=nodes;d->count=nodes;d->sourceCount=count;
 p->sources=xrtCalloc(count,sizeof(*p->sources));p->texts=xrtCalloc(count,sizeof(*p->texts));p->shapes=xrtCalloc(nodes+1,sizeof(*p->shapes));
 d->paths=calloc(count,sizeof(*d->paths));d->declarations=calloc(nodes+1,sizeof(*d->declarations));d->typeDeclarations=calloc(nodes+1,sizeof(*d->typeDeclarations));
 if(!p->sources || !p->texts || !p->shapes || !d->paths || !d->declarations || !d->typeDeclarations)goto done;
 for(size_t i=0;i<count;++i){
  d->paths[i]=copy(sources[i].path);if(!d->paths[i])goto done;
  p->sources[i]=(xide_semantic_source){d->paths[i],sources[i].text,sources[i].kind,sources[i].utf16Prefix};
 }
 size_t current=nativePointsBytes(d);
 for(size_t i=0;i<count;++i){
  native_point_text* entry=&p->texts[i];
  entry->text=xlsSemanticCheckRetainSourceText(owner,i,&entry->bom);
  size_t size=entry->text ? nativeTextSize(entry) : strlen(sources[i].text);
  /* Keep the original admission and charge the retained capacity in full. */
  if(current>TYPED_DEFINITION_BYTES || size>(TYPED_DEFINITION_BYTES-current)/32 ||
     1024>TYPED_DEFINITION_BYTES-current-size*32)goto done;
  size_t available=TYPED_DEFINITION_BYTES-current;
  if(entry->text && xlsTextStorageBytes(entry->text)>available){xlsTextRelease(entry->text);*entry=(native_point_text){0};}
  if(!entry->text){
   enum xls_text_error why=XLS_TEXT_OK;entry->text=xlsTextCreate(sources[i].text,size,8u*1024u*1024u,&why);
   if(!entry->text){invalid=why==XLS_TEXT_ENCODING;goto done;}
  }
  size_t bytes=xlsTextStorageBytes(entry->text);
  if(bytes>available)goto done;
  current+=bytes;
 }
 size_t temporary=(nodes+1)*sizeof(*spans)+(nodes*6+1)*sizeof(*ends)+nodes+1;
 size_t resident=nativePointsBytes(d),cursorBudget=(nodes*4+8)*sizeof(cursor_row);
 if(resident>TYPED_DEFINITION_BYTES || temporary>TYPED_DEFINITION_BYTES-resident || cursorBudget>TYPED_DEFINITION_BYTES-resident-temporary)goto done;
 nativeFunctionsBegin(d,previous,TYPED_DEFINITION_BYTES-resident-temporary-cursorBudget,&reuse);
 resident=nativePointsBytes(d);
 size_t scratch=reuse.keys.Capacity*sizeof(native_function_key);
 if(resident>TYPED_DEFINITION_BYTES || temporary>TYPED_DEFINITION_BYTES-resident || cursorBudget>TYPED_DEFINITION_BYTES-resident-temporary || scratch>TYPED_DEFINITION_BYTES-resident-temporary-cursorBudget)goto done;
 if(budget>TYPED_DEFINITION_BYTES-resident-temporary-cursorBudget-scratch)budget=TYPED_DEFINITION_BYTES-resident-temporary-cursorBudget-scratch;
 spans=calloc(nodes+1,sizeof(*spans));ends=calloc(nodes*6+1,sizeof(*ends));selections=calloc(nodes+1,1);if(!spans || !ends || !selections)goto done;
 size_t functionSlot=0;
 for(size_t i=0;i<nodes;){
  native_function_points* part=p->functions ? &p->functions[functionSlot++] : NULL;
  size_t end=part ? part->info.first+part->info.count : nodes;
  if(part){part->declFirst=d->declCount;part->typeFirst=d->typeCount;part->parentShape=p->shapes[0];}
  if(part && nativeFunctionReuseFacts(d,part,&reuse,&textCharge)){i=end;continue;}
  for(;i<end;++i){
  node n={0};xls_index_fact f;
  if(!nativeShape(d,i,&f,&n) || !typedRange(f.range,(int)f.source,sources,count,&spans[i].full,ends,&used) ||
     !typedRange(f.tokenRange,(int)f.source,sources,count,&spans[i].token,ends,&used) ||
     !typedRange(f.selectionRange,(int)f.selectionSource,sources,count,&spans[i].selection,ends,&used)){invalid=1;goto done;}
  p->shapes[i]=(uint16_t)(n.depth|(n.typeParams ? 512u : 0)|(n.typeConstraint ? 1024u : 0)|(n.kind==5 ? 2048u : 0));
  selections[i]=(unsigned char)(n.declared || n.declaredType);
  if(f.canonical && !nativeTextCharge(&textCharge,strlen(f.canonical),8192)){invalid=1;goto done;}
  if(spans[i].token.source && spans[i].full.source && (spans[i].token.startOffset<spans[i].full.startOffset || spans[i].token.endOffset>spans[i].full.endOffset)){invalid=1;goto done;}
  if(n.declared)d->declarations[d->declCount++]=(declaration){n.declared,i};
  if(n.declaredType)d->typeDeclarations[d->typeCount++]=(declaration){n.declaredType,i};
  }
  if(part){part->declCount=d->declCount-part->declFirst;part->typeCount=d->typeCount-part->typeFirst;}
 }
 int fast=budget ? convertDense(ends,used,sources,count,budget) : -1;
 if(!(fast<0 ? convert(ends,used,sources) : fast)){invalid=1;goto done;}
 if(!xrtArrayInit(&d->cursors,sizeof(cursor_row)))goto done;
 d->lookupReady=1;if(!xrtArrayReserve(&d->cursors,nodes*2) || d->cursors.Capacity>nodes*4+8)goto done;
 functionSlot=0;
 for(size_t i=0;i<nodes;){
  native_function_points* part=p->functions ? &p->functions[functionSlot++] : NULL;
  size_t end=part ? part->info.first+part->info.count : nodes;size_t chargeBefore=textCharge;
  if(part)part->cursorFirst=d->cursors.Count;
  if(part && part->borrowed){
   if(part->nameCharge>4u*1024u*1024u-textCharge){invalid=1;goto done;}
   textCharge+=part->nameCharge;
   if(!nativeFunctionReuseCursors(d,part,&reuse))goto done;
   i=end;
  }else{
   for(;i<end;++i){
  node n={0};xstrview name,header;n.full=spans[i].full;n.token=spans[i].token;n.selection=spans[i].selection;
  if(!n.selection.source && selections[i]){
   unsigned ordinal=0;if(!nativeDeclarationName(index,i,&ordinal) || ordinal>nodes){invalid=1;goto done;}
   if(ordinal)n.selection=spans[ordinal-1].token;
  }
  if(!nodeTextSlices(&n,sources,&name,&header) || (name.Data && !nativeTextCharge(&textCharge,name.Size,512)) || (header.Data && !nativeTextCharge(&textCharge,header.Size,2048))){invalid=1;goto done;}
  int selection=selections[i];
  if(!appendCursor(d,&n.token,(uint32_t)i|(selection && sameSelection(&n.selection,&n.token) ? CURSOR_SELECTION : 0)) ||
     (selection && !sameSelection(&n.selection,&n.token) && !appendCursor(d,&n.selection,(uint32_t)i|CURSOR_SELECTION)))goto done;
   }
   if(part)part->nameCharge=textCharge-chargeBefore;
  }
  if(part){part->cursorCount=d->cursors.Count-part->cursorFirst;
   if(part->cursorCount>1)qsort((cursor_row*)d->cursors.Data+part->cursorFirst,part->cursorCount,sizeof(cursor_row),compareCursor);}
 }
 /* Scratch is no longer read. Independent cache rows add no old model owner. */
 free(spans);spans=NULL;free(ends);ends=NULL;free(selections);selections=NULL;
 nativeFunctionsSeal(d);
 qsort(d->declarations,d->declCount,sizeof(*d->declarations),compareDeclaration);
 for(size_t i=1;i<d->declCount;++i)if(d->declarations[i-1].symbol==d->declarations[i].symbol){invalid=1;goto done;}
 qsort(d->typeDeclarations,d->typeCount,sizeof(*d->typeDeclarations),compareDeclaration);
 size_t unique=0;
 for(size_t i=0;i<d->typeCount;){
  size_t end=i+1;while(end<d->typeCount && d->typeDeclarations[end].symbol==d->typeDeclarations[i].symbol)++end;
  declaration item=d->typeDeclarations[i];node a,b;
  if(!nativePointNode(d,item.node,&a)){invalid=1;goto done;}
  for(size_t j=i+1;j<end;++j){if(!nativePointNode(d,d->typeDeclarations[j].node,&b)){invalid=1;goto done;}if(!sameTypeLocation(&a,&b)){item.node=SIZE_MAX;break;}}
  d->typeDeclarations[unique++]=item;i=end;
 }
 d->typeCount=unique;
 int ordered=1;cursor_row* orderedRows=(cursor_row*)d->cursors.Data;
 for(size_t i=1;ordered && i<d->cursors.Count;++i)ordered=compareCursor(orderedRows+i-1,orderedRows+i)<=0;
 if(!ordered && !xrtArraySort(&d->cursors,compareCursor))goto done;
 cursor_row* rows=(cursor_row*)d->cursors.Data;
 for(size_t i=0;i<d->cursors.Count;){size_t end=i+1;while(end<d->cursors.Count && rows[end].source==rows[i].source)++end;buildCursorTree(rows,i,end);i=end;}
 if(nativePointsBytes(d)>TYPED_DEFINITION_BYTES)goto done;
 xrtArrayUnit(&reuse.keys);free(spans);free(ends);free(selections);return d;
done:
 xrtArrayUnit(&reuse.keys);free(spans);free(ends);free(selections);xideSemanticDefinitionsDestroy(d);
 if(invalid && error){error->code=XIDE_MODEL_INVALID;snprintf(error->message,sizeof(error->message),"Native point navigation facts failed the original projection validation.");}
 return NULL;
}
