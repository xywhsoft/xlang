#ifndef XIDE_SEMANTIC_COMPLETION_H
#define XIDE_SEMANTIC_COMPLETION_H
#include "services/semantic_definition.h"
#include "analysis/text.h"
enum { XIDE_COMPLETION_SHARED_EDIT_RANGE=1, XIDE_COMPLETION_PROPERTY_KIND=2, XIDE_COMPLETION_ENUM_MEMBER_KIND=4 };
/* Caller owns a standard CompletionList. Input sources are borrowed while
   validating all byte/scalar ranges in one sorted pass per source. An optional
   index must describe the identical source bytes, including its original BOM. */
xvalue* xideSemanticCompletion(const xvalue* query,const xide_semantic_source* sources,const xls_text* const* indexed,
 size_t count,const char* path,int offset,int version,int available,int wireFlags,xide_model_error* error);
#endif
