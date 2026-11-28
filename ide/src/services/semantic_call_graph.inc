#include "services/semantic_call_graph.h"

typedef struct call_declaration {span range,selection;uint32_t ordinal;int kind;} call_declaration;
typedef struct call_edge {uint32_t from,to;span site;} call_edge;
struct xide_call_graph {
 xatomic32 references;
 xide_reference_shard* bank;
 size_t items,calls,ownedBytes;
 call_declaration* declarations;
 call_edge* edges;
 unsigned char (*digests)[32];
 uint32_t *outgoing,*incoming,*byTarget;
};

static int callSpanOrder(const span* left,const span* right)
{
 if(left->source!=right->source)return (left->source>right->source)-(left->source<right->source);
 if(left->startOffset!=right->startOffset)return (left->startOffset>right->startOffset)-(left->startOffset<right->startOffset);
 return (left->endOffset>right->endOffset)-(left->endOffset<right->endOffset);
}

static int callDeclarationOrder(const void* a,const void* b)
{
 const call_declaration *left=a,*right=b;
 int order=callSpanOrder(&left->selection,&right->selection);
 return order ? order : unsignedOrder(left->ordinal,right->ordinal);
}

static int callEdgeOrder(const void* a,const void* b)
{
 const call_edge *left=a,*right=b;
 int order=unsignedOrder(left->from,right->from);
 if(!order)order=unsignedOrder(left->to,right->to);
 return order ? order : callSpanOrder(&left->site,&right->site);
}

static int callRangeInside(const span* inner,const span* outer)
{
 return inner->source && inner->source==outer->source && inner->startOffset>=outer->startOffset &&
        inner->endOffset<=outer->endOffset && inner->startOffset<inner->endOffset;
}

static int callDeclaration(const node* n)
{
 return n->kind==12 && n->declared && n->name && callRangeInside(&n->selection,&n->full);
}

static int callItemKind(const xide_semantic_definitions* d,const node* n)
{
 for(unsigned parent=n->parent;parent;parent=d->nodes[parent-1].parent){
  int kind=d->nodes[parent-1].kind;
  if(kind==5 || kind==11)return 6;
  if(kind==12)break;
 }
 return 12;
}

static uint32_t callTarget(const xide_semantic_definitions* d,const uint32_t* aliases,unsigned symbol)
{
 const declaration key={symbol,0};
 const declaration* target=bsearch(&key,d->declarations,d->declCount,sizeof(*d->declarations),compareDeclaration);
 return target && target->node<d->count ? aliases[target->node] : 0;
}

static int callGraphStopped(int (*cancelled)(void*),void* user,size_t i)
{return !(i&63u) && cancelled && cancelled(user);}

static int populateCallGraph(xide_call_graph* graph,xide_semantic_definitions* d,
 const xls_semantic_index* index,uint32_t* aliases,uint32_t* cursor,int (*cancelled)(void*),void* user)
{
 size_t items=0;
 for(size_t i=0;i<d->count;++i){
  if(callGraphStopped(cancelled,user,i))return 0;
  const node* n=d->nodes+i;
  if(callDeclaration(n))graph->declarations[items++]=(call_declaration){n->full,n->selection,(uint32_t)i,callItemKind(d,n)};
 }
 if(items>1)qsort(graph->declarations,items,sizeof(*graph->declarations),callDeclarationOrder);
 for(size_t i=0;i<items;++i){
  if(callGraphStopped(cancelled,user,i))return 0;
  const call_declaration value=graph->declarations[i];
  if(!graph->items || callSpanOrder(&graph->declarations[graph->items-1].selection,&value.selection))
   graph->declarations[graph->items++]=value;
  else if(callSpanOrder(&graph->declarations[graph->items-1].range,&value.range) ||
          graph->declarations[graph->items-1].kind!=value.kind)return 0;
  aliases[value.ordinal]=(uint32_t)graph->items;
 }

 uint32_t owners[DEPTH_LIMIT+1]={0};
 for(size_t i=0;i<d->count;++i){
  if(callGraphStopped(cancelled,user,i))return 0;
  const node* n=d->nodes+i;
  uint32_t owner=owners[n->depth-1];
  if(n->kind==12 || n->kind==5 || n->kind==11)owner=0;
  else{
   uint32_t parent=n->parent ? aliases[n->parent-1] : 0;
   xls_index_fact fact;
   if((owner || parent) && !xlsSemanticIndexFact(index,i,&fact))return 0;
   if(owner && !strcmp(fact.kind,"anon_func"))owner=0;
   else if(parent && !strcmp(fact.kind,"block"))owner=parent;
  }
  owners[n->depth]=owner;
  if(owner && n->call==NODE_CALL && n->target && callRangeInside(&n->full,&graph->declarations[owner-1].range)){
   uint32_t target=callTarget(d,aliases,n->target);
   if(target)graph->edges[graph->calls++]=(call_edge){owner-1,target-1,n->full};
  }
 }
 if(graph->calls>1)qsort(graph->edges,graph->calls,sizeof(*graph->edges),callEdgeOrder);
 size_t unique=0;
 for(size_t i=0;i<graph->calls;++i){
  if(callGraphStopped(cancelled,user,i))return 0;
  const call_edge value=graph->edges[i];
  if(unique && !callEdgeOrder(&graph->edges[unique-1],&value))continue;
  graph->edges[unique++]=value;
  ++graph->outgoing[value.from+1];
  ++graph->incoming[value.to+1];
 }
 graph->calls=unique;
 for(size_t i=0;i<graph->items;++i){
  if(callGraphStopped(cancelled,user,i))return 0;
  graph->outgoing[i+1]+=graph->outgoing[i];
  graph->incoming[i+1]+=graph->incoming[i];
  cursor[i]=graph->incoming[i];
 }
 for(size_t i=0;i<graph->calls;++i){
  if(callGraphStopped(cancelled,user,i))return 0;
  graph->byTarget[cursor[graph->edges[i].to]++]=(uint32_t)i;
 }
 return !cancelled || !cancelled(user);
}

xide_call_graph* xideSemanticCallGraphRetain(xide_call_graph* graph)
{if(graph)xrtAtomic32FetchAdd(&graph->references,1,XMEMORY_RELAXED);return graph;}
void xideSemanticCallGraphRelease(xide_call_graph* graph)
{
 if(!graph || xrtAtomic32FetchSub(&graph->references,1,XMEMORY_ACQ_REL)!=1)return;
 xideSemanticReferenceShardRelease(graph->bank);
 xrtFree(graph->declarations);xrtFree(graph->edges);xrtFree(graph->incoming);
 xrtFree(graph->outgoing);xrtFree(graph->byTarget);xrtFree(graph->digests);xrtFree(graph);
}

xide_call_graph* xideSemanticCallGraphCreate(xls_projection_store* cache,xls_semantic_check* check,
 const xide_semantic_source* sources,size_t count,size_t limit,int (*cancelled)(void*),void* user,xide_model_error* error)
{
 if(error)*error=(xide_model_error){0};
 if(!limit || limit>XIDE_REFERENCE_BYTES || (cancelled && cancelled(user)))goto invalid;
 xls_projection* lease=NULL;
 xide_semantic_definitions* d=xideSemanticDefinitionsAcquireTyped(cache,check,sources,count,&lease,NULL,error);
 if(!d)return NULL;
 xide_call_graph* graph=NULL;
 uint32_t *aliases=NULL,*cursor=NULL;
 size_t items=0,edges=0,bytes=sizeof(*graph);
 for(size_t i=0;i<d->count;++i){
  if(callGraphStopped(cancelled,user,i))goto done;
  const node* n=d->nodes+i;
  items+=callDeclaration(n);
  edges+=n->call==NODE_CALL && n->target!=0;
 }
 /* Native navigation has already bounded the node count below 2^31.
    Check counts before converting offsets to its compact 32-bit ranges. */
 if(d->count>UINT32_MAX || items>limit/sizeof(call_declaration) || edges>limit/sizeof(call_edge) || count>limit/32u ||
    !referenceCharge(&bytes,count*32u,limit) ||
    !referenceCharge(&bytes,items*sizeof(call_declaration),limit) ||
    !referenceCharge(&bytes,edges*sizeof(call_edge),limit) ||
    !referenceCharge(&bytes,(2*(items+1)+edges)*sizeof(uint32_t),limit))goto done;
 size_t peak=bytes;
 if(d->count>limit/sizeof(uint32_t) || !referenceCharge(&peak,(d->count+items)*sizeof(uint32_t),limit) ||
    peak>=limit)goto done;
 graph=xrtCalloc(1,sizeof(*graph));if(!graph)goto done;
 xrtAtomic32Init(&graph->references,1);graph->ownedBytes=bytes;
 graph->digests=count ? xrtMalloc(count*sizeof(*graph->digests)) : NULL;
 for(size_t i=0;i<count;++i){
  xls_check_source source;
  if(!graph->digests || callGraphStopped(cancelled,user,i) || !xlsSemanticCheckSource(check,i,&source)){
   xideSemanticCallGraphRelease(graph);graph=NULL;goto done;
  }
  memcpy(graph->digests[i],source.textSha256,sizeof(*graph->digests));
 }
 graph->bank=referenceShardCapture(d,sources,count,limit-peak,NULL);
 graph->declarations=items ? xrtMalloc(items*sizeof(*graph->declarations)) : NULL;
 graph->edges=edges ? xrtMalloc(edges*sizeof(*graph->edges)) : NULL;
 graph->outgoing=xrtCalloc(items+1,sizeof(*graph->outgoing));
 graph->incoming=xrtCalloc(items+1,sizeof(*graph->incoming));
 graph->byTarget=edges ? xrtMalloc(edges*sizeof(*graph->byTarget)) : NULL;
 aliases=d->count ? xrtCalloc(d->count,sizeof(*aliases)) : NULL;
 cursor=items ? xrtMalloc(items*sizeof(*cursor)) : NULL;
 if(!graph->bank || (items && (!graph->declarations || !cursor)) ||
    (edges && (!graph->edges || !graph->byTarget)) || !graph->incoming || !graph->outgoing ||
    (d->count && !aliases) || !populateCallGraph(graph,d,xlsSemanticCheckTypedIndex(check),aliases,cursor,cancelled,user)){
  xideSemanticCallGraphRelease(graph);graph=NULL;
 }
done:
 xrtFree(aliases);xrtFree(cursor);xideSemanticDefinitionsReleaseTyped(d,lease);
 if(graph)return graph;
invalid:
 if(error){error->code=XIDE_MODEL_INVALID;snprintf(error->message,sizeof(error->message),"Unable to capture bounded native call hierarchy facts.");}
 return NULL;
}

xide_reference_shard* xideSemanticCallGraphRetainShard(xide_call_graph* graph)
{return graph ? xideSemanticReferenceShardRetain(graph->bank) : NULL;}
int xideSemanticCallGraphInfo(const xide_call_graph* graph,xide_call_graph_info* info)
{
 if(info)*info=(xide_call_graph_info){0};
 if(!graph || !info)return 0;
 *info=(xide_call_graph_info){graph->items,graph->calls,graph->ownedBytes,graph->ownedBytes+graph->bank->bytes};
 return 1;
}
static size_t findCallSource(const xide_call_graph* graph,const char* path)
{
 const xide_reference_shard* bank=graph->bank;
 for(size_t i=0;i<bank->sources;++i)if(!strcmp(bank->source[i].path,path))return i+1;
 for(size_t i=0;i<bank->sources;++i)if(xidePathLexicalEqual(bank->source[i].path,path))return i+1;
 return 0;
}
static size_t findCallDeclaration(const xide_call_graph* graph,size_t source,uint32_t start,uint32_t end)
{
 span selection={.source=(int)source,.startOffset=(int)start,.endOffset=(int)end};
 size_t lo=0,hi=graph->items;
 while(lo<hi){
  size_t mid=lo+(hi-lo)/2;
  if(callSpanOrder(&graph->declarations[mid].selection,&selection)<0)lo=mid+1;else hi=mid;
 }
 return lo<graph->items && !callSpanOrder(&graph->declarations[lo].selection,&selection) ? lo : SIZE_MAX;
}
enum xide_reference_match xideSemanticCallGraphFind(const xide_call_graph* graph,const xide_reference_key* key,size_t* item)
{
 if(item)*item=SIZE_MAX;
 if(!graph || !key || !item)return XIDE_REFERENCE_INVALID;
 size_t source=findCallSource(graph,key->path);
 if(!source)return XIDE_REFERENCE_MATCH;
 const reference_source* text=graph->bank->source+source-1;
 if(text->kind!=key->kind || text->prefix!=key->prefix || text->size!=key->size ||
    memcmp(text->text,key->text,key->size))return XIDE_REFERENCE_SOURCE_CHANGED;
 *item=findCallDeclaration(graph,source,key->start,key->end);
 return XIDE_REFERENCE_MATCH;
}
enum xide_reference_match xideSemanticCallGraphFindIdentity(const xide_call_graph* graph,const char* path,
 const xide_call_identity* identity,size_t* item)
{
 if(item)*item=SIZE_MAX;
 if(!graph || !path || !identity || !item || identity->end<=identity->start || identity->end>INT_MAX)
  return XIDE_REFERENCE_INVALID;
 size_t source=findCallSource(graph,path);
 if(!source)return XIDE_REFERENCE_MATCH;
 const reference_source* text=graph->bank->source+source-1;
 if(!(text->kind&1) || text->prefix!=identity->utf16Prefix ||
    memcmp(graph->digests[source-1],identity->sha256,sizeof(identity->sha256)))return XIDE_REFERENCE_SOURCE_CHANGED;
 if(identity->end<=text->size)*item=findCallDeclaration(graph,source,identity->start,identity->end);
 return XIDE_REFERENCE_MATCH;
}
static xide_call_range callWireRange(const span* s)
{
 return (xide_call_range){{s->start.line,s->start.character,s->startOffset},{s->end.line,s->end.character,s->endOffset}};
}
int xideSemanticCallGraphItem(const xide_call_graph* graph,size_t index,xide_call_item* out)
{
 if(out)*out=(xide_call_item){0};
 if(!graph || !out || index>=graph->items)return 0;
 const call_declaration* node=graph->declarations+index;
 const reference_source* source=graph->bank->source+node->selection.source-1;
 *out=(xide_call_item){.path=source->path,
  .name={source->text+node->selection.startOffset,(size_t)(node->selection.endOffset-node->selection.startOffset)},
  .kind=node->kind,.range=callWireRange(&node->range),.selection=callWireRange(&node->selection),
  .identity={.start=(uint32_t)node->selection.startOffset,.end=(uint32_t)node->selection.endOffset,.utf16Prefix=source->prefix}};
 memcpy(out->identity.sha256,graph->digests[node->selection.source-1],sizeof(out->identity.sha256));
 return 1;
}
int xideSemanticCallGraphCalls(const xide_call_graph* graph,size_t item,int incoming,xide_call_view* view)
{
 if(view)*view=(xide_call_view){0};
 if(!graph || !view || item>=graph->items || (incoming!=0 && incoming!=1))return 0;
 const uint32_t* offsets=incoming ? graph->incoming : graph->outgoing;
 *view=(xide_call_view){graph,offsets[item],offsets[item+1]-offsets[item],incoming};
 return 1;
}
int xideSemanticCallGraphCallAt(const xide_call_view* view,size_t index,xide_call_site* out)
{
 if(out)*out=(xide_call_site){0};
 if(!view || !view->graph || !out || index>=view->count ||
    view->first>view->graph->calls || view->count>view->graph->calls-view->first)return 0;
 const xide_call_graph* graph=view->graph;
 size_t at=view->first+index;
 const call_edge* edge=graph->edges+(view->incoming ? graph->byTarget[at] : at);
 *out=(xide_call_site){edge->from,edge->to,callWireRange(&edge->site)};
 return 1;
}
