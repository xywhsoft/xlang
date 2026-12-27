#pragma once

#include "sciter_functor_abi.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct xl_sciter_event_view xl_sciter_event_view;
typedef int (*xl_sciter_event_handler)(const xl_sciter_event_view *view, void *user);

typedef struct xl_sciter_mouse_event {
    unsigned command;
    int x;
    int y;
    int view_x;
    int view_y;
    unsigned buttons;
    unsigned modifiers;
    unsigned cursor;
    int on_icon;
    unsigned dragging_mode;
} xl_sciter_mouse_event;

typedef struct xl_sciter_key_event {
    unsigned command;
    unsigned key_code;
    unsigned modifiers;
} xl_sciter_key_event;

typedef struct xl_sciter_focus_event {
    unsigned command;
    unsigned cause;
    int cancel;
} xl_sciter_focus_event;

typedef struct xl_sciter_scroll_event {
    unsigned command;
    int position;
    int vertical;
    unsigned source;
    unsigned reason;
} xl_sciter_scroll_event;

typedef struct xl_sciter_gesture_event {
    unsigned command;
    int x;
    int y;
    int view_x;
    int view_y;
} xl_sciter_gesture_event;

typedef struct xl_sciter_legacy_gesture_event {
    unsigned flags;
    unsigned delta_time;
    int delta_x;
    int delta_y;
    double delta_value;
} xl_sciter_legacy_gesture_event;

typedef struct xl_sciter_exchange_event {
    unsigned command;
    int x;
    int y;
    int view_x;
    int view_y;
    unsigned mode;
} xl_sciter_exchange_event;

int xl_sciter_event_prepare_window(void *window, void **result);
int xl_sciter_event_prepare_element(void *element, void **result);
int xl_sciter_event_window_subscribe(void *window, unsigned mask, xl_sciter_event_handler invoke, void *user, const xl_sciter_functor_owner *owner, void *subscription);
int xl_sciter_event_mark_asset(void *element, const char *name, size_t length, void *subscription);
int xl_sciter_event_element_subscribe(void *element, unsigned mask, xl_sciter_event_handler invoke, void *user, const xl_sciter_functor_owner *owner, void *subscription);
int xl_sciter_event_close(void *subscription);
int xl_sciter_event_active(void *subscription);
void xl_sciter_event_release(void *subscription);
unsigned xl_sciter_event_group(const xl_sciter_event_view *view);
int xl_sciter_event_initialization(const xl_sciter_event_view *view, unsigned *command);
int xl_sciter_event_method_id(const xl_sciter_event_view *view, unsigned *method);
int xl_sciter_event_method_empty(const xl_sciter_event_view *view, int empty);
int xl_sciter_event_method_value(const xl_sciter_event_view *view, void *value);
int xl_sciter_event_behavior(const xl_sciter_event_view *view, unsigned *command, uintptr_t *reason);
int xl_sciter_event_timer_id(const xl_sciter_event_view *view, uintptr_t *timer_id);
int xl_sciter_event_listener(const xl_sciter_event_view *view, void **result);
int xl_sciter_event_target(const xl_sciter_event_view *view, void **result);
int xl_sciter_event_source(const xl_sciter_event_view *view, void **result);
int xl_sciter_event_copy_data(const xl_sciter_event_view *view, void **result);
int xl_sciter_event_behavior_name(const xl_sciter_event_view *view, void **data, size_t *length);
int xl_sciter_event_arrival(const xl_sciter_event_view *view, unsigned *type, unsigned *status, unsigned *size);
int xl_sciter_event_arrival_uri(const xl_sciter_event_view *view, void **data, size_t *length);
int xl_sciter_event_arrival_bytes(const xl_sciter_event_view *view, void **data, size_t *length, int *present);
int xl_sciter_event_request_data(void *element, const char *url, size_t length, unsigned type, void *source);
int xl_sciter_event_http_request(void *element, unsigned type, unsigned method, const char *const *names, const char *const *values, int count, const char *url, size_t length);
int xl_sciter_event_set_timer(void *element, unsigned milliseconds, uintptr_t timer_id);
int xl_sciter_event_egl_proc(void *element, const char *name, size_t length, void **address);
int xl_sciter_event_egl_send(void *element, unsigned command, uintptr_t reason);
int xl_sciter_event_request_frame(void *element, unsigned command, uintptr_t reason);
int xl_sciter_event_request_paint(void *element);
int xl_sciter_event_send(void *element, unsigned command, void *source, uintptr_t reason, int *handled);
int xl_sciter_event_post(void *element, unsigned command, void *source, uintptr_t reason);

int xl_sciter_event_mouse(const xl_sciter_event_view *view, xl_sciter_mouse_event *result);
int xl_sciter_event_key(const xl_sciter_event_view *view, xl_sciter_key_event *result);
int xl_sciter_event_focus(const xl_sciter_event_view *view, xl_sciter_focus_event *result);
int xl_sciter_event_scroll(const xl_sciter_event_view *view, xl_sciter_scroll_event *result);
int xl_sciter_event_gesture(const xl_sciter_event_view *view, xl_sciter_gesture_event *result);
int xl_sciter_event_legacy_gesture(const xl_sciter_event_view *view, xl_sciter_legacy_gesture_event *result);
int xl_sciter_event_exchange(const xl_sciter_event_view *view, xl_sciter_exchange_event *result);
int xl_sciter_event_mouse_cursor(const xl_sciter_event_view *view, unsigned cursor);
int xl_sciter_event_focus_cancel(const xl_sciter_event_view *view, int cancel);
int xl_sciter_event_exchange_mode(const xl_sciter_event_view *view, unsigned mode);
int xl_sciter_event_dragging(const xl_sciter_event_view *view, void **result);
int xl_sciter_event_traverse_mouse(void *element, xl_sciter_mouse_event event, void *dragging, int *handled);
int xl_sciter_event_traverse_key(void *element, xl_sciter_key_event event, int *handled);
int xl_sciter_event_fire(void *element, unsigned command, void *source, uintptr_t reason,
                         const char *name, size_t name_length, int has_name, void *data, int post, int *handled);

#ifdef __cplusplus
}
#endif
