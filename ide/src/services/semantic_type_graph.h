#ifndef XIDE_SEMANTIC_TYPE_GRAPH_H
#define XIDE_SEMANTIC_TYPE_GRAPH_H
#include "services/semantic_reference_shard.h"
#ifdef XLS_COMPILER_XRT

typedef struct xide_type_graph xide_type_graph;
typedef struct xide_type_range {xide_lsp_position start,end;} xide_type_range;
typedef struct xide_type_identity {
 unsigned char sha256[32];
 uint32_t start,end;
 int utf16Prefix;
} xide_type_identity;
typedef struct xide_type_item {
 const char* path;
 xstrview name;
 int kind;
 xide_type_range range,selection;
 xide_type_identity identity;
} xide_type_item;
typedef struct xide_type_point {const char* path;int line,character;} xide_type_point;
typedef struct xide_type_graph_info {size_t items,relations,bytes;} xide_type_graph_info;
typedef struct xide_type_view {
 const xide_type_graph* graph;
 size_t first,count;
 int subtypes;
} xide_type_view;
enum xide_type_relation {XIDE_TYPE_EXTENDS=1,XIDE_TYPE_PROTOCOL_WITNESS=2};

/* One successful checked owner. Edges are direct typed class inheritance
 * and compiler-proven protocol witnesses in that owner. Structural matches
 * that have no native witness, builtins and generated types with no source
 * declaration do not yield edges. Item numbers are local to the capture.
 *
 * Only paths, digests, names, positions and the sorted edges are retained.
 * The limit includes all graph allocations. Borrowed check/navigation and
 * the library sort stack are additional. Warm navigation can be reused via
 * cache. A point selects its bound nominal type, including through checked
 * alias targets, or SIZE_MAX when there is no source-backed type.
 * Point and selected must both be present or both absent.
 *
 * This layer performs no I/O and has no workspace completeness guarantee.
 * A caller must guard source state and select compatible checked owners
 * before publishing or composing their results. */
xide_type_graph* xideSemanticTypeGraphCreate(xls_projection_store*,xls_semantic_check*,
 const xide_semantic_source*,size_t,const xide_type_point*,size_t*,size_t,
 int (*cancelled)(void*),void*,xide_model_error*);
xide_type_graph* xideSemanticTypeGraphRetain(xide_type_graph*);
void xideSemanticTypeGraphRelease(xide_type_graph*);
int xideSemanticTypeGraphInfo(const xide_type_graph*,xide_type_graph_info*);
/* Items and views borrow the immutable graph. A matching source with no
 * declaration at the interval returns MATCH with SIZE_MAX. */
enum xide_reference_match xideSemanticTypeGraphFind(const xide_type_graph*,const char*,
 const xide_type_identity*,size_t*);
int xideSemanticTypeGraphItem(const xide_type_graph*,size_t,xide_type_item*);
int xideSemanticTypeGraphNeighbors(const xide_type_graph*,size_t,int subtypes,xide_type_view*);
int xideSemanticTypeGraphNeighborAt(const xide_type_view*,size_t,size_t*,unsigned* relation);
#endif
#endif
