#ifndef XIDE_SEMANTIC_HIERARCHY_H
#define XIDE_SEMANTIC_HIERARCHY_H
#include "protocol/lsp_wire.h"
#ifdef XLS_COMPILER_XRT
enum xide_hierarchy_kind {XIDE_HIERARCHY_CALL=1,XIDE_HIERARCHY_TYPE=2};
typedef struct xide_hierarchy_range {xide_lsp_position start,end;} xide_hierarchy_range;
typedef struct xide_hierarchy_identity {
 unsigned char sha256[32];
 uint32_t start,end;
 int utf16Prefix;
} xide_hierarchy_identity;
typedef struct xide_hierarchy_item {
 const char* path;
 xstrview name;
 int kind;
 xide_hierarchy_range range,selection;
 xide_hierarchy_identity identity;
} xide_hierarchy_item;
#endif
#endif
