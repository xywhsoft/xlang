#include "xl6_text_value.h"
#include "xl6_native_handle.h"
#include "src/api/xl_foreign_error.h"

/* xbuffer owns raw bytes only; it cannot retain a language object/callback. */
XL6_DEFINE_NATIVE_LEAF_HANDLE_POLICY(xl6BufferHandlePolicyV1Get,xl6BufferDestroyV1)
