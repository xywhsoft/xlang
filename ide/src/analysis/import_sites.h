#ifndef XLANG_ANALYSIS_IMPORT_SITES_H
#define XLANG_ANALYSIS_IMPORT_SITES_H
#include "analysis/module_graph.h"

/* Source imports only. Each occurrence has its own half-open byte span in
 * the compiler input (no BOM), including the quotes of a string literal.
 * Both paths borrow the completed graph. No filesystem resolution here. */
typedef struct xls_import_site {
 const char *importer,*target;
 size_t start,end;
} xls_import_site;
size_t xlsModuleGraphImportCount(const xls_module_graph* graph);
int xlsModuleGraphImportAt(const xls_module_graph* graph,size_t index,xls_import_site* site);

struct XL6_SourceReport;
/* Called synchronously after a successful source merge, also on namespace
 * reuse. Only an observed direct edge and the original spelling are eligible. */
void xlsModuleGraphRecordImport(struct XL6_SourceReport* report,const char* importer,
 const char* target,size_t keywordEnd,const char* spelling);
#endif
