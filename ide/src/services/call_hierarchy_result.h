#ifndef XIDE_CALL_HIERARCHY_RESULT_H
#define XIDE_CALL_HIERARCHY_RESULT_H
#include "services/reference_results.h"
#include "platform/text_file.h"

enum xide_call_result_kind {
 XIDE_CALL_PREPARE=1,XIDE_CALL_INCOMING,XIDE_CALL_OUTGOING,XIDE_CALL_JUMP,
 XIDE_TYPE_PREPARE,XIDE_TYPE_SUBTYPES,XIDE_TYPE_SUPERTYPES,XIDE_TYPE_JUMP
};

typedef struct xide_call_group {
 char *path,*label;
 const xvalue *item,*sites;
 size_t first;
} xide_call_group;

typedef struct xide_call_result {
 xide_call_group* groups;
 size_t count,rows;
 xide_text_file snapshot;
 xfileinfo identity;
 xide_lsp_position start,end;
} xide_call_result;

/* Call and type hierarchy decoding and source verification on the shared navigation
 * worker. A jump job supplies an item, a range and optional synced text. */
void xideCallDecode(xide_reference_result*,int kind,int (*cancelled)(void*),void*);
int xideCallDiskCurrent(const char* path,const xfileinfo*);
const xide_call_group* xideCallResultRow(const xide_call_result*,size_t row,size_t* site);
#endif
