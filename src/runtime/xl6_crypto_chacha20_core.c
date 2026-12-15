#include "xl6_crypto_chacha20_internal.h"

/* Compile the resident entry directly. TCC would otherwise emit a forwarding
 * call and pass three views by value a second time on the managed path. */
#define XL6_CHACHA20_MANAGED_RESULT
#include "xl6_crypto_chacha20_raw.h"
#undef XL6_CHACHA20_MANAGED_RESULT
