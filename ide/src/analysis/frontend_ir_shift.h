#ifndef XLS_FRONTEND_IR_SHIFT_H
#define XLS_FRONTEND_IR_SHIFT_H
#include "analysis/frontend_sem.h"
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
/* Only for the synchronous check owning the current and preceding inputs.
 * Entity store, domain and live projections are checked by the IR consumer. */
int xlsFrontendSemIrShiftMatches(const xls_sem_memo*,const struct xls_typed_module*,size_t,
    const struct xls_typed_input_identity* previous,const xarray* priorOrder,const xls_lexical_symbols* current);
#endif
#endif
