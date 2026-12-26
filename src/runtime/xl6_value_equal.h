#ifndef XL6_VALUE_EQUAL_H
#define XL6_VALUE_EQUAL_H
#include "xl6_text_value.h"

/* Both operands are borrowed. Mixed wire and resident containers are read
 * under bounded scopes. Same-representation equality stays with XRT. */
XL6_TEXT_API bool xl6ValueEqualV1(const xvalue*, const xvalue*);
#endif
