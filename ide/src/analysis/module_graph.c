#include "analysis/frontend_module_graph.h"
#include "analysis/frontend_type_labels.h"
#include "analysis/frontend_cancel.h"
#include "analysis/import_sites.h"
#include "analysis/report_index.h"
#include <xrt.h>
#include <string.h>
#define GRAPH_BYTES (8u*1024u*1024u)
#define GRAPH_NODES 65536u
#define GRAPH_EDGES 262144u
typedef struct module_node {xls_type_labels* types;char* path;uint64_t identity;unsigned roles,source;} module_node;
typedef struct module_edge {uint32_t from,to;} module_edge;
typedef struct module_site {module_edge edge;uint32_t start,end;} module_site;
struct xls_module_graph {xatomic32 references;xls_module_store* store;xls_context* context;xarray nodes,edges,sources,sites;size_t bytes,root;};
typedef struct graph_pending {xls_module_graph* graph;xmap nodes,edges;size_t labels,limit;size_t typeBytes;int failed,entered,expanded,noSites,noTypes;} graph_pending;
static _Thread_local xls_module_graph_scope* active;
void xlsModuleGraphDecline(void)
{graph_pending* p=active ? active->state : NULL;if(p)p->failed=1;}
static xbytesview label(const char* s){return (xbytesview){(const unsigned char*)s,strlen(s)+1};}
static size_t storage(const graph_pending* p)
{
 const xls_module_graph* g=p->graph;
 return sizeof(*p)+sizeof(*g)+xlsContextBytes(g->context)+p->labels+g->nodes.Capacity*sizeof(module_node)+g->edges.Capacity*sizeof(module_edge)+g->sources.Capacity*sizeof(uint64_t)+g->nodes.Count*sizeof(uint32_t)+g->edges.Count*sizeof(module_edge);
}
static void dropSites(graph_pending* p)
{
 xrtArrayUnit(&p->graph->sites);p->graph->sites=(xarray){0};p->noSites=1;
}
static void dropTypeLabels(xls_module_graph* g)
{
 for(size_t i=0;i<g->nodes.Count;++i){
  module_node* n=xrtArrayGet(&g->nodes,i);
  if(n->types){xlsTypeLabelsUnit(n->types);xrtFree(n->types);n->types=NULL;}
 }
}
static void declineTypeLabels(graph_pending* p)
{
 dropTypeLabels(p->graph);p->typeBytes=0;p->noTypes=1;
}
int xlsModuleGraphWantsLabels(void)
{
 graph_pending* p=active ? active->state : NULL;
 return p && !p->failed && !p->noTypes;
}
static int budget(graph_pending* p)
{
 size_t used=storage(p);
 if(used>p->limit)p->failed=1;
 else if(p->graph->sites.Capacity*sizeof(module_site)>p->limit-used)dropSites(p);
 if(!p->failed && p->typeBytes>p->limit-used-p->graph->sites.Capacity*sizeof(module_site))
  declineTypeLabels(p);
 return !p->failed;
}
void xlsModuleGraphTypeLabel(const char* path,const char* internal,const char* ns,const char* name)
{
 if(!xlsModuleGraphWantsLabels() || !path)return;
 graph_pending* p=active->state;
 const uint32_t* at=xrtMapConstGet(&p->nodes,label(path));
 if(!at)return;
 module_node* n=xrtArrayGet(&p->graph->nodes,*at);
 if(!n->types){
  if(!(n->types=xrtCalloc(1,sizeof(*n->types)))){declineTypeLabels(p);return;}
  p->typeBytes+=sizeof(*n->types);
 }
 xls_type_labels* t=n->types;
 size_t old=t->labelBytes+t->labelCount*sizeof(type_label)+t->display.Capacity;
 if(!xlsTypeLabelsAdd(t,internal,ns,name)){declineTypeLabels(p);return;}
 p->typeBytes+=t->labelBytes+t->labelCount*sizeof(type_label)+t->display.Capacity-old;
 if(p->typeBytes>1024u*1024u || p->typeBytes>p->limit)declineTypeLabels(p);
}
char* xlsModuleGraphDisplayType(const xls_module_graph* g,unsigned source,char* owned)
{
 if(!g || !source || !owned)return owned;
 for(size_t i=0;i<g->nodes.Count;++i){
  const module_node* n=xrtArrayConstGet(&g->nodes,i);
  if(n->source==source)return xlsTypeLabelsApply(n->types,owned);
 }
 return owned;
}
xls_module_graph* xlsModuleGraphRetain(xls_module_graph* g){if(g)xrtAtomic32FetchAdd(&g->references,1,XMEMORY_RELAXED);return g;}
void xlsModuleGraphRelease(xls_module_graph* g)
{
 if(!g || xrtAtomic32FetchSub(&g->references,1,XMEMORY_ACQ_REL)!=1)return;
 dropTypeLabels(g);
 for(size_t i=0;i<g->nodes.Count;++i)xrtFree(((module_node*)xrtArrayGet(&g->nodes,i))->path);
 xrtArrayUnit(&g->sites);
 xrtArrayUnit(&g->nodes);xrtArrayUnit(&g->edges);xrtArrayUnit(&g->sources);xlsContextRelease(g->context);xlsModuleStoreRelease(g->store);xrtFree(g);
}
static void pendingFree(graph_pending* p)
{if(p){xrtMapUnit(&p->nodes);xrtMapUnit(&p->edges);xlsModuleGraphRelease(p->graph);xrtFree(p);}}
void xlsModuleGraphBegin(xls_module_graph_scope* scope,xls_module_store* store,xls_context* context,size_t bytes)
{
 if(!scope)return;
 *scope=(xls_module_graph_scope){active,NULL};active=scope;
 if(!store || !bytes)return;
 if(bytes>GRAPH_BYTES)bytes=GRAPH_BYTES;
 graph_pending* p=xrtCalloc(1,sizeof(*p));xls_module_graph* g=xrtCalloc(1,sizeof(*g));
 if(g){xrtAtomic32Init(&g->references,1);g->store=xlsModuleStoreRetain(store);g->context=xlsContextRetain(context);}
 if(p)p->graph=g;else xlsModuleGraphRelease(g);
 if(!p || !g || !xrtMapInit(&p->nodes,sizeof(uint32_t)) || !xrtMapInit(&p->edges,sizeof(unsigned char)) || !xrtArrayInit(&g->nodes,sizeof(module_node)) || !xrtArrayInit(&g->edges,sizeof(module_edge)) || !xrtArrayInit(&g->sources,sizeof(uint64_t))){pendingFree(p);return;}
 p->limit=bytes;scope->state=p;budget(p);
}
static uint32_t node(graph_pending* p,const char* path)
{
 if(p->failed)return UINT32_MAX;
 size_t bytes=path ? strlen(path)+1 : 0;
 if(bytes<2 || bytes>262145 || !xrtPathIsAbs(path) || !xrtUtf8Valid((xstrview){path,bytes-1},NULL)){p->failed=1;return UINT32_MAX;}
 uint32_t* old=xrtMapGet(&p->nodes,label(path));if(old)return *old;
 if(p->graph->nodes.Count>=GRAPH_NODES || bytes>(p->limit-p->labels)/2){p->failed=1;return UINT32_MAX;}
 module_node fresh={.path=xrtStrDup(path)};uint32_t at=(uint32_t)p->graph->nodes.Count;
 if(!fresh.path || !xrtArrayPush(&p->graph->nodes,&fresh)){xrtFree(fresh.path);p->failed=1;return UINT32_MAX;}
 p->labels+=bytes*2;
 if(!xrtMapSet(&p->nodes,label(path),&at) || !budget(p)){p->failed=1;return UINT32_MAX;}return at;
}
void xlsModuleGraphImport(char* const* stack,size_t count)
{
 graph_pending* p=active ? active->state : NULL;if(!p || p->failed)return;
 if(!stack || !count || count>GRAPH_NODES){p->failed=1;return;}
 uint32_t to=node(p,stack[count-1]);if(to==UINT32_MAX)return;
 if(count==1){if(p->entered && p->graph->root!=to){p->failed=1;return;}p->entered=1;p->graph->root=to;((module_node*)xrtArrayGet(&p->graph->nodes,to))->roles|=XLS_MODULE_ENTRY;return;}
 uint32_t from=node(p,stack[count-2]);if(from==UINT32_MAX)return;
 module_edge edge={from,to};xbytesview key={(const unsigned char*)&edge,sizeof(edge)};unsigned char one=1;
 if(xrtMapHas(&p->edges,key))return;
 if(p->graph->edges.Count>=GRAPH_EDGES || !xrtMapSet(&p->edges,key,&one) || !xrtArrayPush(&p->graph->edges,&edge) || !budget(p))p->failed=1;
}
/* Skip only complete blocks before the target. Comments can be nested and
 * can themselves contain the exact module name. */
static size_t skipImportGap(const char* text,size_t size,size_t at)
{
 for(;;){
  while(at<size && (text[at]==' ' || text[at]=='\t'))++at;
  if(at+1>=size || text[at]!='/' || text[at+1]!='*')return at;
  size_t depth=1;at+=2;
  while(depth && at+1<size){
   if(text[at]=='/' && text[at+1]=='*'){++depth;at+=2;}
   else if(text[at]=='*' && text[at+1]=='/'){--depth;at+=2;}
   else ++at;
  }
  if(depth)return size;
 }
}
/* The parser retains the import keyword's token range and target spelling,
 * not the target token. Match only at that offset, never search the line.
 * A dotted name may contain horizontal space around its separators. */
static int targetSpan(const XL6_SourceReportItem* row,size_t at,const char* name,module_site* site)
{
 if(!row->text || !(row->kind&XL6_SOURCE_REPORT_SOURCE) || at>=row->size || row->size>UINT32_MAX)return 0;
 const char* text=row->text;
 at=skipImportGap(text,row->size,at);
 site->start=(uint32_t)at;
 int quoted=*name=='"' || *name=='\'';
 for(size_t i=0;name[i];++i){
  if(!quoted && i && (name[i]=='.' || name[i-1]=='.'))
   while(at<row->size && (text[at]==' ' || text[at]=='\t'))++at;
  if(at>=row->size || text[at++]!=name[i])return 0;
 }
 site->end=(uint32_t)at;
 return site->start<site->end;
}
void xlsModuleGraphRecordImport(XL6_SourceReport* report,const char* importer,
 const char* target,size_t keywordEnd,const char* spelling)
{
 graph_pending* p=active ? active->state : NULL;
 if(!p || p->failed || p->noSites || !report || !report->complete || !importer || !target || !keywordEnd || !spelling)return;
 uint32_t *from=xrtMapGet(&p->nodes,label(importer)),*to=xrtMapGet(&p->nodes,label(target));
 if(!from || !to)return;
 module_site site={.edge={*from,*to}};
 if(!xrtMapHas(&p->edges,(xbytesview){(const unsigned char*)&site.edge,sizeof(site.edge)}))return;
 size_t index=0;
 if(xlsReportIndexLookup(report,importer,XLS_REPORT_SOURCE,&index)==2){
  for(index=0;index<report->count;++index)if(!strcmp(report->items[index].path,importer))break;
 }
 if(index>=report->count || strcmp(report->items[index].path,importer) ||
    !targetSpan(&report->items[index],keywordEnd,spelling,&site))return;
 xarray* sites=&p->graph->sites;
 if(sites->Count>=4096 || (!sites->Count && !xrtArrayInit(sites,sizeof(site))) ||
    !xrtArrayPush(sites,&site))dropSites(p);
 else budget(p);
}
void xlsModuleGraphExpanded(char* const* stack,size_t count,int accepted)
{
 graph_pending* p=active ? active->state : NULL;if(!p || p->failed || count!=1)return;
 module_node* root=p->entered ? xrtArrayGet(&p->graph->nodes,p->graph->root) : NULL;
 if(!stack || !root || strcmp(root->path,stack[0]))p->failed=1;else p->expanded=accepted!=0;
}
xls_module_graph* xlsModuleGraphEnd(xls_module_graph_scope* scope,const XL6_SourceReport* report)
{
 if(!scope || active!=scope)return NULL;
 active=scope->previous;graph_pending* p=scope->state;scope->state=NULL;
 if(!p)return NULL;
 xls_module_graph* g=p->graph;
 if(!p->failed && p->entered && p->expanded && report && report->complete && report->count && report->items && report->count<=512){
  if(!xrtArrayResize(&g->sources,report->count))p->failed=1;
  for(size_t i=0;!p->failed && i<report->count;++i){
   uint32_t at=node(p,report->items[i].path);if(at==UINT32_MAX)break;
   module_node* n=xrtArrayGet(&g->nodes,at);if(n->source){p->failed=1;break;}
   n->source=(unsigned)i+1;n->roles|=(unsigned)report->items[i].kind;
  }
  const xls_context_spec* context=xlsContextSpec(g->context);
  if(context)for(size_t i=0;!p->failed && i<context->lists[XLS_CONTEXT_MEMBERS].count;++i){
   const char* path=context->lists[XLS_CONTEXT_MEMBERS].items[i];uint32_t* at=xrtMapGet(&p->nodes,label(path));
   if(at)((module_node*)xrtArrayGet(&g->nodes,*at))->roles|=XLS_MODULE_DECLARED_MEMBER;
   if(!(i%64) && xlsFrontendCancelPoll())p->failed=1;
  }
  budget(p);
  for(size_t i=0;!p->failed && i<g->nodes.Count;++i){
   module_node* n=xrtArrayGet(&g->nodes,i);n->identity=xlsModuleStoreIdentity(g->store,n->path);
   if(!n->identity || (!(i%64) && xlsFrontendCancelPoll()))p->failed=1;
   if(n->source)*(uint64_t*)xrtArrayGet(&g->sources,n->source-1)=n->identity;
  }
  if(!p->failed){g->bytes=sizeof(*g)+p->typeBytes+xlsContextBytes(g->context)+p->labels/2+g->nodes.Capacity*sizeof(module_node)+g->edges.Capacity*sizeof(module_edge)+g->sources.Capacity*sizeof(uint64_t)+g->sites.Capacity*sizeof(module_site);p->graph=NULL;}
 }
 xls_module_graph* result=p->graph ? NULL : g;pendingFree(p);return result;
}
xls_module_graph_info xlsModuleGraphInfo(const xls_module_graph* g)
{return g ? (xls_module_graph_info){g->nodes.Count,g->edges.Count,g->sources.Count,g->bytes,((const module_node*)xrtArrayConstGet(&g->nodes,g->root))->identity} : (xls_module_graph_info){0};}
const xls_context* xlsModuleGraphContext(const xls_module_graph* g){return g ? g->context : NULL;}
const xls_module_store* xlsModuleGraphStore(const xls_module_graph* g){return g ? g->store : NULL;}
int xlsModuleGraphNode(const xls_module_graph* g,size_t at,xls_module_node* out)
{
 if(out)*out=(xls_module_node){0};
 if(!g || !out || at>=g->nodes.Count)return 0;
 const module_node* n=xrtArrayConstGet(&g->nodes,at);*out=(xls_module_node){n->identity,n->path,n->roles,n->source};return 1;
}
int xlsModuleGraphEdge(const xls_module_graph* g,size_t at,xls_module_edge* out)
{
 if(out)*out=(xls_module_edge){0};
 if(!g || !out || at>=g->edges.Count)return 0;
 const module_edge* e=xrtArrayConstGet(&g->edges,at);const module_node *from=xrtArrayConstGet(&g->nodes,e->from),*to=xrtArrayConstGet(&g->nodes,e->to);*out=(xls_module_edge){from->identity,to->identity};return 1;
}
uint64_t xlsModuleGraphSource(const xls_module_graph* g,size_t source)
{return g && source && source<=g->sources.Count ? *(const uint64_t*)xrtArrayConstGet(&g->sources,source-1) : 0;}
size_t xlsModuleGraphImportCount(const xls_module_graph* g){return g ? g->sites.Count : 0;}
int xlsModuleGraphImportAt(const xls_module_graph* g,size_t index,xls_import_site* out)
{
 if(out)*out=(xls_import_site){0};
 if(!g || !out || index>=g->sites.Count)return 0;
 const module_site* site=xrtArrayConstGet(&g->sites,index);
 const module_node *from=xrtArrayConstGet(&g->nodes,site->edge.from),*to=xrtArrayConstGet(&g->nodes,site->edge.to);
 if(!from->source || !to->source || !(from->roles&to->roles&XLS_MODULE_SOURCE))return 0;
 *out=(xls_import_site){from->path,to->path,site->start,site->end};return 1;
}
