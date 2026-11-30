#ifndef XIDE_SEMANTIC_IMPLEMENTATION_H
#define XIDE_SEMANTIC_IMPLEMENTATION_H

#ifdef XLS_COMPILER_XRT
#include "services/language_check.h"
#include "services/semantic_definition.h"

/* Locations from the checked compilation only. JSON null means no matching
 * source implementation; NULL means that the checked result is unavailable. */
xvalue* xideSemanticImplementations(xide_semantic_definitions*,const xls_semantic_check*,const char*,int,int);
xvalue* xideSemanticNavigationPointImplementations(const xide_navigation_snapshot*,const char*,int,int);
xvalue* xideLanguageCheckImplementations(xide_language_check*,const char*,int,int,int,int proof);
#endif

#endif
