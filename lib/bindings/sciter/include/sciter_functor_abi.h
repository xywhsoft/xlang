#pragma once

#include "sciter_binding_abi.h"
#include <__xl_runtime/xrt_decl.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct xl_sciter_functor_call xl_sciter_functor_call;

typedef struct {
    xrtownershipref reference;
    bool (*Hold)(const void *);
    bool (*Drop)(const void *);
} xl_sciter_functor_owner;

typedef int (*xl_sciter_functor_invoke)(xl_sciter_functor_call *call, void *user);
typedef void (*xl_sciter_functor_release)(void *user);

int xl_sciter_value_set_functor(void *value, xl_sciter_functor_invoke invoke,
                                void *user, const xl_sciter_functor_owner *owner);
int xl_sciter_value_set_functor_with_release(void *value, xl_sciter_functor_invoke invoke,
                                             void *user, const xl_sciter_functor_owner *owner,
                                             xl_sciter_functor_release release, void *release_user,
                                             const xl_sciter_functor_owner *release_owner);
unsigned xl_sciter_functor_count(const xl_sciter_functor_call *call);
const xl_sciter_value_view *xl_sciter_functor_argument(const xl_sciter_functor_call *call, unsigned index);
int xl_sciter_functor_set_int(xl_sciter_functor_call *call, int number, unsigned type, unsigned units);
int xl_sciter_functor_set_int64(xl_sciter_functor_call *call, int64_t number, unsigned type, unsigned units);
int xl_sciter_functor_set_float(xl_sciter_functor_call *call, double number, unsigned type, unsigned units);
int xl_sciter_functor_set_text(xl_sciter_functor_call *call, const char *data, size_t length, unsigned units);
int xl_sciter_functor_set_bytes(xl_sciter_functor_call *call, const char *data, size_t length, unsigned units);
int xl_sciter_functor_set_value(xl_sciter_functor_call *call, void *value);

#ifdef __cplusplus
}
#endif
