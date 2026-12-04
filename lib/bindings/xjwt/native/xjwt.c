/* The compiler may have included xlang_xjwt.h for its ABI witnesses already.
 * The upstream implementation section can be included independently. */
#include "xlang_xjwt.h"

#define XJWT_IMPLEMENTATION
#include "../vendor/xjwt.h"
