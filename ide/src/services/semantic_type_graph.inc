#include "services/semantic_type_graph.h"

typedef struct type_graph_item {span range,selection;xstrview name;int kind;} type_graph_item;
typedef struct type_graph_edge {uint32_t derived,base;unsigned relation;} type_graph_edge;
struct xide_type_graph {
 xatomic32 refs;
 size_t bytes,sources,items,relations;
 xide_type_source* source;
 type_graph_item* item;
 type_graph_edge *parents,*children;
 char* strings;
};

static int typeGraphDeclaration(const node* n)
{
 return (n->kind==5 || n->kind==10 || n->kind==11 || n->kind==23) &&
        callRangeInside(&n->selection,&n->full);
}

static int typeGraphItemOrder(const void* a,const void* b)
{
 const type_graph_item *left=a,*right=b;
 return callSpanOrder(&left->selection,&right->selection);
}

static int typeGraphParentOrder(const void* a,const void* b)
{
 const type_graph_edge *left=a,*right=b;
 int order=unsignedOrder(left->derived,right->derived);
 return order ? order : unsignedOrder(left->base,right->base);
}

static int typeGraphChildOrder(const void* a,const void* b)
{
 const type_graph_edge *left=a,*right=b;
 int order=unsignedOrder(left->base,right->base);
 return order ? order : unsignedOrder(left->derived,right->derived);
}

static size_t typeGraphFindSpan(const xide_type_graph* graph,const span* selection)
{
 type_graph_item key={.selection=*selection};
 const type_graph_item* found=graph->items ? bsearch(&key,graph->item,graph->items,
                                                   sizeof(*graph->item),typeGraphItemOrder) : NULL;
 return found ? (size_t)(found-graph->item) : SIZE_MAX;
}

static size_t typeGraphItemForNode(const xide_type_graph* graph,xide_semantic_definitions* d,size_t at)
{
 for(size_t followed=0;at<d->count;++followed){
  const node* n=d->nodes+at;
  if(typeGraphDeclaration(n))return typeGraphFindSpan(graph,&n->selection);
  /* The typed alias owns its target type as its first syntax child.
   * Follow proven TypeId/ABI pairs and keep aliases out of the edge set. */
  if(n->kind!=26 || n->genericType || followed>=d->typeCount || at+1>=d->count)return SIZE_MAX;
  const node* target=n+1;
  if(target->parent!=at+1 || !target->typeSyntax || !target->referencedType)return SIZE_MAX;
  size_t next=typeDeclaration(d,target->referencedType,target->typeAbi);
  if(next==at)return SIZE_MAX;
  at=next;
 }
 return SIZE_MAX;
}

static void typeGraphAddEdge(xide_type_graph* graph,xide_semantic_definitions* d,const XL6_IrModule* ir,
 XL6_IrNodeId child,XL6_IrTypeId childType,XL6_IrNodeId parent,XL6_IrTypeId parentType,unsigned relation)
{
 size_t from=typeGraphItemForNode(graph,d,implementationType(d,ir,child,childType));
 size_t to=typeGraphItemForNode(graph,d,implementationType(d,ir,parent,parentType));
 if(from!=SIZE_MAX && to!=SIZE_MAX && from!=to)
  graph->parents[graph->relations++]=(type_graph_edge){(uint32_t)from,(uint32_t)to,relation};
}

static int typeGraphEdges(xide_type_graph* graph,xide_semantic_definitions* d,const XL6_IrModule* ir,
 int (*cancelled)(void*),void* user)
{
 for(size_t i=0;i<ir->classLayoutCount;++i){
  if(callGraphStopped(cancelled,user,i))return 0;
  const XL6_IrClassLayout* row=ir->classLayouts+i;
  if(row->baseDeclaration || row->baseType)
   typeGraphAddEdge(graph,d,ir,row->declaration,row->type,row->baseDeclaration,row->baseType,XIDE_TYPE_EXTENDS);
 }
 for(size_t i=0;i<ir->protocolDispatchImplCount;++i){
  if(callGraphStopped(cancelled,user,i))return 0;
  const XL6_IrProtocolDispatchImpl* row=ir->protocolDispatchImpls+i;
  if(row->slot>=ir->protocolDispatchSlotCount)return 0;
  const XL6_IrProtocolDispatchSlot* slot=ir->protocolDispatchSlots+row->slot;
  typeGraphAddEdge(graph,d,ir,row->ownerDeclaration,row->ownerType,slot->protocolDeclaration,slot->protocolType,
                   XIDE_TYPE_PROTOCOL_WITNESS);
 }
 if(graph->relations<2){
  if(graph->relations)graph->children[0]=graph->parents[0];
  return 1;
 }
 qsort(graph->parents,graph->relations,sizeof(*graph->parents),typeGraphParentOrder);
 size_t unique=0;
 for(size_t i=0;i<graph->relations;++i){
  if(callGraphStopped(cancelled,user,i))return 0;
  const type_graph_edge value=graph->parents[i];
  if(unique && !typeGraphParentOrder(graph->parents+unique-1,&value))
   graph->parents[unique-1].relation|=value.relation;
  else graph->parents[unique++]=value;
 }
 graph->relations=unique;
 memcpy(graph->children,graph->parents,unique*sizeof(*graph->children));
 qsort(graph->children,unique,sizeof(*graph->children),typeGraphChildOrder);
 return 1;
}

xide_type_graph* xideSemanticTypeGraphRetain(xide_type_graph* graph)
{
 if(graph)xrtAtomic32FetchAdd(&graph->refs,1,XMEMORY_RELAXED);
 return graph;
}
void xideSemanticTypeGraphRelease(xide_type_graph* graph)
{
 if(!graph || xrtAtomic32FetchSub(&graph->refs,1,XMEMORY_ACQ_REL)!=1)return;
 xrtFree(graph->source);xrtFree(graph->item);xrtFree(graph->parents);
 xrtFree(graph->children);xrtFree(graph->strings);xrtFree(graph);
}

xide_type_graph* xideSemanticTypeGraphCreate(xls_projection_store* cache,xls_semantic_check* check,
 const xide_semantic_source* sources,size_t count,const xide_type_point* point,size_t* selected,size_t limit,
 int (*cancelled)(void*),void* user,xide_model_error* error)
{
 if(error)*error=(xide_model_error){0};
 if(selected)*selected=SIZE_MAX;
 if(!limit || limit>XIDE_REFERENCE_BYTES || (!!point)!=(!!selected) ||
    (point && (!point->path || point->line<0 || point->character<0)) || (cancelled && cancelled(user)))goto invalid;
 const XL6_IrModule* ir=xlsSemanticCheckIr(check);
 if(!ir || (ir->classLayoutCount && !ir->classLayouts) ||
    (ir->protocolDispatchImplCount && (!ir->protocolDispatchImpls || !ir->protocolDispatchSlots)) ||
    ir->classLayoutCount>limit/sizeof(type_graph_edge) ||
    ir->protocolDispatchImplCount>limit/sizeof(type_graph_edge)-ir->classLayoutCount)goto invalid;
 const size_t edgeSlots=ir->classLayoutCount+ir->protocolDispatchImplCount;
 xls_projection* lease=NULL;
 xide_semantic_definitions* d=xideSemanticDefinitionsAcquireTyped(cache,check,sources,count,&lease,NULL,error);
 if(!d)return NULL;
 xide_type_graph* graph=NULL;
 size_t items=0,strings=0,bytes=sizeof(*graph),selectedItem=SIZE_MAX;
 for(size_t i=0;i<count;++i)
  if(!referenceCharge(&strings,strlen(sources[i].path)+1,limit))goto failed;
 for(size_t i=0;i<d->count;++i){
  if(callGraphStopped(cancelled,user,i))goto failed;
  const node* n=d->nodes+i;
  if(!typeGraphDeclaration(n))continue;
  if(!referenceCharge(&strings,(size_t)(n->selection.endOffset-n->selection.startOffset)+1,limit))goto failed;
  ++items;
 }
 if(items>limit/sizeof(type_graph_item) ||
    !referenceCharge(&bytes,count*sizeof(xide_type_source),limit) ||
    !referenceCharge(&bytes,items*sizeof(type_graph_item),limit) ||
    !referenceCharge(&bytes,2u*edgeSlots*sizeof(type_graph_edge),limit) ||
    !referenceCharge(&bytes,strings,limit))goto failed;
 graph=xrtCalloc(1,sizeof(*graph));
 if(!graph)goto failed;
 xrtAtomic32Init(&graph->refs,1);graph->bytes=bytes;graph->sources=count;
 graph->source=xrtMalloc(count*sizeof(*graph->source));
 graph->item=items ? xrtMalloc(items*sizeof(*graph->item)) : NULL;
 graph->parents=edgeSlots ? xrtMalloc(edgeSlots*sizeof(*graph->parents)) : NULL;
 graph->children=edgeSlots ? xrtMalloc(edgeSlots*sizeof(*graph->children)) : NULL;
 graph->strings=xrtMalloc(strings);
 if(!graph->source || !graph->strings || (items && !graph->item) ||
    (edgeSlots && (!graph->parents || !graph->children)))goto failed;
 char* label=graph->strings;
 for(size_t i=0;i<count;++i){
  xls_check_source source;
  if(callGraphStopped(cancelled,user,i) || !xlsSemanticCheckSource(check,i,&source))goto failed;
  size_t length=strlen(sources[i].path)+1;
  memcpy(label,sources[i].path,length);
  graph->source[i].path=label;
  graph->source[i].kind=sources[i].kind;graph->source[i].utf16Prefix=sources[i].utf16Prefix;
  memcpy(graph->source[i].sha256,source.textSha256,sizeof(source.textSha256));
  label+=length;
 }
 for(size_t i=0;i<d->count;++i){
  if(callGraphStopped(cancelled,user,i))goto failed;
  const node* n=d->nodes+i;
  if(!typeGraphDeclaration(n))continue;
  const span* name=&n->selection;
  size_t length=(size_t)(name->endOffset-name->startOffset);
  memcpy(label,sources[name->source-1].text+name->startOffset,length);
  label[length]=0;
  graph->item[graph->items++]=(type_graph_item){n->full,*name,{label,length},n->kind};
  label+=length+1;
 }
 if(graph->items>1)qsort(graph->item,graph->items,sizeof(*graph->item),typeGraphItemOrder);
 size_t unique=0;
 for(size_t i=0;i<graph->items;++i){
  if(callGraphStopped(cancelled,user,i))goto failed;
  const type_graph_item value=graph->item[i];
  if(!unique || typeGraphItemOrder(graph->item+unique-1,&value))graph->item[unique++]=value;
  else if(graph->item[unique-1].kind!=value.kind ||
          callSpanOrder(&graph->item[unique-1].range,&value.range))goto failed;
 }
 graph->items=unique;
 if(!typeGraphEdges(graph,d,ir,cancelled,user))goto failed;
 if(point){
  int source=sourceFor(d,point->path);size_t decl;
  if(!source)goto failed;
  size_t at=selectNode(d,source,point->line,point->character,&decl);
  selectedItem=typeGraphItemForNode(graph,d,decl);
  if(selectedItem==SIZE_MAX){
   if(!typeFactDeclaration(d,xlsSemanticCheckTypedIndex(check),at,&decl))goto failed;
   selectedItem=typeGraphItemForNode(graph,d,decl);
  }
 }
 if((cancelled && cancelled(user)) || !xlsSemanticCheckTypedIndex(check))goto failed;
 xideSemanticDefinitionsReleaseTyped(d,lease);
 if(selected)*selected=selectedItem;
 return graph;
failed:
 xideSemanticTypeGraphRelease(graph);
 xideSemanticDefinitionsReleaseTyped(d,lease);
invalid:
 if(error){error->code=XIDE_MODEL_INVALID;snprintf(error->message,sizeof(error->message),"Unable to capture bounded native type hierarchy facts.");}
 return NULL;
}

int xideSemanticTypeGraphInfo(const xide_type_graph* graph,xide_type_graph_info* out)
{
 if(out)*out=(xide_type_graph_info){0};
 if(!graph || !out)return 0;
 *out=(xide_type_graph_info){graph->items,graph->relations,graph->bytes};
 return 1;
}

const xide_type_source* xideSemanticTypeGraphSource(const xide_type_graph* graph,size_t index)
{return graph && index<graph->sources ? graph->source+index : NULL;}

enum xide_reference_match xideSemanticTypeGraphFind(const xide_type_graph* graph,const char* path,
 const xide_type_identity* identity,size_t* out)
{
 if(out)*out=SIZE_MAX;
 if(!graph || !path || !identity || !out || identity->start>=identity->end || identity->end>INT_MAX ||
    (identity->utf16Prefix!=0 && identity->utf16Prefix!=1))return XIDE_REFERENCE_INVALID;
 size_t index=0;
 while(index<graph->sources && strcmp(graph->source[index].path,path))++index;
 if(index==graph->sources){
  for(index=0;index<graph->sources;++index)if(xidePathLexicalEqual(graph->source[index].path,path))break;
 }
 if(index==graph->sources)return XIDE_REFERENCE_MATCH;
 const xide_type_source* source=graph->source+index;
 if(source->utf16Prefix!=identity->utf16Prefix || memcmp(source->sha256,identity->sha256,sizeof(source->sha256)))
  return XIDE_REFERENCE_SOURCE_CHANGED;
 span selection={.source=(int)index+1,.startOffset=(int)identity->start,.endOffset=(int)identity->end};
 *out=typeGraphFindSpan(graph,&selection);
 return XIDE_REFERENCE_MATCH;
}

static xide_type_range typeGraphRange(const span* s)
{
 return (xide_type_range){{s->start.line,s->start.character,s->startOffset},{s->end.line,s->end.character,s->endOffset}};
}

int xideSemanticTypeGraphItem(const xide_type_graph* graph,size_t index,xide_type_item* out)
{
 if(out)*out=(xide_type_item){0};
 if(!graph || !out || index>=graph->items)return 0;
 const type_graph_item* item=graph->item+index;
 const xide_type_source* source=graph->source+item->selection.source-1;
 *out=(xide_type_item){.path=source->path,.name=item->name,.kind=item->kind,
  .range=typeGraphRange(&item->range),.selection=typeGraphRange(&item->selection),
  .identity={.start=(uint32_t)item->selection.startOffset,.end=(uint32_t)item->selection.endOffset,.utf16Prefix=source->utf16Prefix}};
 memcpy(out->identity.sha256,source->sha256,sizeof(source->sha256));
 return 1;
}

static size_t typeGraphBound(const type_graph_edge* edges,size_t count,uint32_t item,int subtypes,int upper)
{
 size_t lo=0,hi=count;
 while(lo<hi){
  size_t mid=lo+(hi-lo)/2;uint32_t key=subtypes ? edges[mid].base : edges[mid].derived;
  if(key<item || (upper && key==item))lo=mid+1;else hi=mid;
 }
 return lo;
}

int xideSemanticTypeGraphNeighbors(const xide_type_graph* graph,size_t item,int subtypes,xide_type_view* out)
{
 if(out)*out=(xide_type_view){0};
 if(!graph || !out || item>=graph->items || (subtypes!=0 && subtypes!=1))return 0;
 const type_graph_edge* edges=subtypes ? graph->children : graph->parents;
 size_t first=typeGraphBound(edges,graph->relations,(uint32_t)item,subtypes,0);
 size_t last=typeGraphBound(edges,graph->relations,(uint32_t)item,subtypes,1);
 *out=(xide_type_view){graph,first,last-first,subtypes};
 return 1;
}

int xideSemanticTypeGraphNeighborAt(const xide_type_view* view,size_t index,size_t* out,unsigned* relation)
{
 if(out)*out=SIZE_MAX;
 if(relation)*relation=0;
 if(!view || !view->graph || !out || !relation || index>=view->count ||
    (view->subtypes!=0 && view->subtypes!=1) || view->first>view->graph->relations ||
    view->count>view->graph->relations-view->first)return 0;
 const type_graph_edge* edges=view->subtypes ? view->graph->children : view->graph->parents;
 const type_graph_edge* edge=edges+view->first+index;
 *out=view->subtypes ? edge->derived : edge->base;
 *relation=edge->relation;
 return 1;
}
