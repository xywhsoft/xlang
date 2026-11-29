#ifndef XIDE_LANGUAGE_CHECK_ENVELOPE_H
#define XIDE_LANGUAGE_CHECK_ENVELOPE_H

#include "services/language_check.h"

/* Owned protocol envelope. Mutate only top-level fields, then publish
   read-only. The source guard keeps its original immutable values. */
xvalue* xideLanguageCheckEnvelope(xide_language_check* check);

#endif
