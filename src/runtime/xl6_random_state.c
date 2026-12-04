#include "xl6_text_value.h"
#define XL6_RANDOM_STATE_RESIDENT
#include "xl6_random_state.h"
#undef XL6_RANDOM_STATE_RESIDENT
#include "xl6_native_handle.h"
#include "src/api/xl_foreign_error.h"
XL6_DEFINE_NATIVE_LEAF_HANDLE_POLICY(xl6RandomStateHandlePolicyV1Get,xl6_xrt_rng_destroy)
