#ifndef XIDE_SEMANTIC_CALL_GRAPH_H
#define XIDE_SEMANTIC_CALL_GRAPH_H
#include "services/semantic_reference_shard.h"
#ifdef XLS_COMPILER_XRT

typedef struct xide_call_graph xide_call_graph;
typedef struct xide_call_range { xide_lsp_position start,end; } xide_call_range;
typedef struct xide_call_identity {
 unsigned char sha256[32];
 uint32_t start,end;
 int utf16Prefix;
} xide_call_identity;
typedef struct xide_call_item {
 const char* path;
 xstrview name;
 int kind;
 xide_call_range range,selection;
 xide_call_identity identity;
} xide_call_item;
typedef struct xide_call_site {size_t from,to;xide_call_range range;} xide_call_site;
typedef struct xide_call_view {
 const xide_call_graph* graph;
 size_t first,count;
 int incoming;
} xide_call_view;
typedef struct xide_call_graph_info {size_t items,calls,ownedBytes,bytes;} xide_call_graph_info;

/* One checked provider, its original bound CALL nodes and source-backed
 * declarations. The same immutable reference bank backs both projections.
 * The budget includes that bank, graph payload and construction scratch.
 * No AST, parser/index owner, navigation cache or input guard is retained.
 * A caller must establish complete scope coverage and validate input guards
 * before publishing. Each item/edge number belongs only to this graph. */
xide_call_graph* xideSemanticCallGraphCreate(xls_projection_store*,xls_semantic_check*,
 const xide_semantic_source*,size_t,size_t,int (*cancelled)(void*),void*,xide_model_error*);
xide_call_graph* xideSemanticCallGraphRetain(xide_call_graph*);
void xideSemanticCallGraphRelease(xide_call_graph*);
xide_reference_shard* xideSemanticCallGraphRetainShard(xide_call_graph*);
int xideSemanticCallGraphInfo(const xide_call_graph*,xide_call_graph_info*);
/* Exact declaration identity from the existing navigation resolver.
 * MATCH with item==SIZE_MAX means no source-backed callable at that key. */
enum xide_reference_match xideSemanticCallGraphFind(const xide_call_graph*,const xide_reference_key*,size_t* item);
/* A protocol item carries the original checked source digest and declaration
 * interval. Resolve again in the current guarded graph before using it. */
enum xide_reference_match xideSemanticCallGraphFindIdentity(const xide_call_graph*,const char* path,
 const xide_call_identity*,size_t* item);
/* Item fields and views borrow the graph. Each site range is in its caller. */
int xideSemanticCallGraphItem(const xide_call_graph*,size_t,xide_call_item*);
int xideSemanticCallGraphCalls(const xide_call_graph*,size_t,int incoming,xide_call_view*);
int xideSemanticCallGraphCallAt(const xide_call_view*,size_t,xide_call_site*);
#endif
#endif
