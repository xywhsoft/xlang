#pragma once

#include "sciter_functor_abi.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct xl_sciter_event_view xl_sciter_event_view;
typedef int (*xl_sciter_event_handler)(const xl_sciter_event_view *view, void *user);

int xl_sciter_event_prepare_window(void *window, void **result);
int xl_sciter_event_prepare_element(void *element, void **result);
int xl_sciter_event_window_subscribe(void *window, unsigned mask, xl_sciter_event_handler invoke, void *user, const xl_sciter_functor_owner *owner, void *subscription);
int xl_sciter_event_element_subscribe(void *element, unsigned mask, xl_sciter_event_handler invoke, void *user, const xl_sciter_functor_owner *owner, void *subscription);
int xl_sciter_event_close(void *subscription);
int xl_sciter_event_active(void *subscription);
void xl_sciter_event_release(void *subscription);
unsigned xl_sciter_event_group(const xl_sciter_event_view *view);
int xl_sciter_event_initialization(const xl_sciter_event_view *view, unsigned *command);
int xl_sciter_event_behavior(const xl_sciter_event_view *view, unsigned *command, uintptr_t *reason);
int xl_sciter_event_timer_id(const xl_sciter_event_view *view, uintptr_t *timer_id);
int xl_sciter_event_listener(const xl_sciter_event_view *view, void **result);
int xl_sciter_event_target(const xl_sciter_event_view *view, void **result);
int xl_sciter_event_source(const xl_sciter_event_view *view, void **result);
int xl_sciter_event_copy_data(const xl_sciter_event_view *view, void **result);
int xl_sciter_event_behavior_name(const xl_sciter_event_view *view, void **data, size_t *length);
int xl_sciter_event_set_timer(void *element, unsigned milliseconds, uintptr_t timer_id);
int xl_sciter_event_send(void *element, unsigned command, void *source, uintptr_t reason, int *handled);
int xl_sciter_event_post(void *element, unsigned command, void *source, uintptr_t reason);

#ifdef __cplusplus
}
#endif
