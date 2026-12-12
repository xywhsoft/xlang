#ifndef XIDE_LANGUAGE_CURSOR_ADAPTER_H
#define XIDE_LANGUAGE_CURSOR_ADAPTER_H
#include "services/language_check.h"

/* The server serializes each kind of cursor query, including guard retirement.
 * Its dedicated XRT pool and wake target must outlive all borrowed checks.
 * A NULL pool retains the independent worker fallback. */
xide_language_check* xideLanguageCheckStartPooledCompletion(xls_context* context,int configured,
 xide_toolchains* cache,const char* compiler,const char* directory,xls_worker* actor,
 const xls_analysis_document* documents,size_t count,const char* trigger,
 const char* queryPath,int line,int character,const xide_language_analysis_options* options,
 xtaskpool* adapter,xide_model_error* error);

xide_language_check* xideLanguageCheckStartPooledSignature(xls_context* context,int configured,
 xide_toolchains* cache,const char* compiler,const char* directory,xls_worker* actor,
 const xls_analysis_document* documents,size_t count,const char* trigger,
 const char* queryPath,int line,int character,unsigned flags,
 const xide_language_analysis_options* options,xtaskpool* adapter,xide_model_error* error);

#endif
