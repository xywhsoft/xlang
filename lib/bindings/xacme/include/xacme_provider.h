#ifndef XL_ACME_PROVIDER_H
#define XL_ACME_PROVIDER_H

#include "xrt_decl.h"

/* The resident lookup reads the view synchronously and returns a signed
 * index or -1. The C text-view parameter also accepts static literals. */
extern int64_t xl6AcmeProviderIndexV1(xstrview);

static inline int64_t xlAcmeProviderIndex(xstrview name)
{
    return xl6AcmeProviderIndexV1(name);
}

#endif
