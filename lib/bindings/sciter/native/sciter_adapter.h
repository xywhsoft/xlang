#pragma once

#include "../include/sciter_dom_abi.h"
#include "../include/sciter_events_abi.h"
#include "../include/sciter_functor_abi.h"
#include "../include/sciter_window_abi.h"
#include "sciter_resource_adapter.h"
#include "sciter_graphics_adapter.h"

#include "../include/sciter_binding_abi.h"

struct xl_sciter_factory_view {
    void *object;
    bool writing;
};

struct SciterOperations;
struct SciterValue;

struct SciterArchive {
    const SciterOperations *ops;
};

struct SciterEventOperations {
    int (*prepare_window)(void *window, void **result);
    int (*prepare_element)(void *element, void **result);
    int (*window_subscribe)(void *window, unsigned mask, xl_sciter_event_handler invoke, void *user, const xl_sciter_functor_owner *owner, void *subscription);
    int (*mark_element_asset)(void *element, const char *name, size_t length, void *subscription);
    int (*element_subscribe)(void *element, unsigned mask, xl_sciter_event_handler invoke, void *user, const xl_sciter_functor_owner *owner, void *subscription);
    int (*close)(void *subscription);
    int (*active)(void *subscription);
    void (*release)(void *subscription);
    unsigned (*group)(const xl_sciter_event_view *view);
    int (*initialization)(const xl_sciter_event_view *view, unsigned *command);
    int (*method_id)(const xl_sciter_event_view *view, unsigned *method);
    int (*method_empty)(const xl_sciter_event_view *view, int empty);
    int (*method_value)(const xl_sciter_event_view *view, SciterValue *value);
    int (*behavior)(const xl_sciter_event_view *view, unsigned *command, uintptr_t *reason);
    int (*timer_id)(const xl_sciter_event_view *view, uintptr_t *timer_id);
    int (*listener)(const xl_sciter_event_view *view, void **result);
    int (*target)(const xl_sciter_event_view *view, void **result);
    int (*source)(const xl_sciter_event_view *view, void **result);
    int (*copy_data)(const xl_sciter_event_view *view, SciterValue **result);
    int (*behavior_name)(const xl_sciter_event_view *view, void **data, size_t *length);
    int (*arrival)(const xl_sciter_event_view *view, unsigned *type, unsigned *status, unsigned *size);
    int (*arrival_uri)(const xl_sciter_event_view *view, void **data, size_t *length);
    int (*arrival_bytes)(const xl_sciter_event_view *view, void **data, size_t *length, int *present);
    int (*request_data)(void *element, const char *url, size_t length, unsigned type, void *source);
    int (*http_request)(void *element, unsigned type, unsigned method, const char *const *names, const char *const *values, int count, const char *url, size_t length);
    int (*set_timer)(void *element, unsigned milliseconds, uintptr_t timer_id);
    int (*egl_proc)(void *element, const char *name, size_t length, void **address);
    int (*egl_send)(void *element, unsigned command, uintptr_t reason);
    int (*request_frame)(void *element, unsigned command, uintptr_t reason);
    int (*request_paint)(void *element);
    int (*send)(void *element, unsigned command, void *source, uintptr_t reason, int *handled);
    int (*post)(void *element, unsigned command, void *source, uintptr_t reason);
    int (*mouse)(const xl_sciter_event_view *view, xl_sciter_mouse_event *result);
    int (*key)(const xl_sciter_event_view *view, xl_sciter_key_event *result);
    int (*focus)(const xl_sciter_event_view *view, xl_sciter_focus_event *result);
    int (*scroll)(const xl_sciter_event_view *view, xl_sciter_scroll_event *result);
    int (*gesture)(const xl_sciter_event_view *view, xl_sciter_gesture_event *result);
    int (*legacy_gesture)(const xl_sciter_event_view *view, xl_sciter_legacy_gesture_event *result);
    int (*exchange)(const xl_sciter_event_view *view, xl_sciter_exchange_event *result);
    int (*mouse_cursor)(const xl_sciter_event_view *view, unsigned cursor);
    int (*focus_cancel)(const xl_sciter_event_view *view, int cancel);
    int (*exchange_mode)(const xl_sciter_event_view *view, unsigned mode);
    int (*dragging)(const xl_sciter_event_view *view, void **result);
    int (*traverse_mouse)(void *element, xl_sciter_mouse_event event, void *dragging, int *handled);
    int (*traverse_key)(void *element, xl_sciter_key_event event, int *handled);
    int (*fire)(void *element, unsigned command, void *source, uintptr_t reason,
                const char *name, size_t name_length, int has_name, SciterValue *data, int post, int *handled);
    const SciterOperations *engine;
};

struct SciterEventSubscription {
    const SciterEventOperations *ops;
};

struct xl_sciter_event_view {
    const SciterEventOperations *ops;
    void *window;
    void *listener;
    unsigned group;
    void *payload;
};

struct SciterDomOperations {
    int (*root)(void *window, void **result);
    int (*focus)(void *window, void **result);
    int (*find)(void *window, int x, int y, void **result);
    int (*element_by_uid)(void *window, unsigned uid, void **result);
    void (*close)(void *handle);
    int (*element_count)(void *element, unsigned *result);
    int (*element_child)(void *element, unsigned index, void **result);
    int (*element_parent)(void *element, void **result);
    int (*element_index)(void *element, unsigned *result);
    int (*element_uid)(void *element, unsigned *result);
    int (*element_tag)(void *element, void **data, size_t *length);
    int (*element_text)(void *element, void **data, size_t *length);
    int (*element_set_text)(void *element, const char *data, size_t length);
    int (*element_as_node)(void *element, void **result);
    int (*node_as_element)(void *node, void **result);
    int (*node_type)(void *node, unsigned *result);
    int (*node_count)(void *node, unsigned *result);
    int (*node_child)(void *node, unsigned index, void **result);
    int (*node_first)(void *node, void **result);
    int (*node_last)(void *node, void **result);
    int (*node_next)(void *node, void **result);
    int (*node_previous)(void *node, void **result);
    int (*node_parent)(void *node, void **result);
    int (*node_text)(void *node, void **data, size_t *length);
    int (*node_set_text)(void *node, const char *data, size_t length);
    int (*get_html)(void *element, int outer, void **data, size_t *length);
    int (*set_html)(void *element, const char *data, size_t length, unsigned where);
    int (*attribute_count)(void *element, unsigned *result);
    int (*attribute_name)(void *element, unsigned index, void **data, size_t *length, int *present);
    int (*attribute_value)(void *element, unsigned index, void **data, size_t *length, int *present);
    int (*attribute)(void *element, const char *name, size_t name_length, void **data, size_t *length, int *present);
    int (*set_attribute)(void *element, const char *name, size_t name_length, const char *value, size_t value_length, int has_value);
    int (*clear_attributes)(void *element);
    int (*style)(void *element, const char *name, size_t name_length, void **data, size_t *length, int *present);
    int (*set_style)(void *element, const char *name, size_t name_length, const char *value, size_t value_length, int has_value);
    int (*sort)(void *element, unsigned first, unsigned end, xl_sciter_element_comparator compare, void *user);
    int (*show_popup)(void *popup, void *anchor, unsigned placement);
    int (*show_popup_at)(void *popup, int x, int y, unsigned placement);
    int (*hide_popup)(void *element);
    int (*swap)(void *element, void *peer);
    int (*select_w)(void *element, const char *selector, size_t length, xl_sciter_element_visitor visit, void *user);
    int (*select_n)(void *element, const char *selector, size_t length, xl_sciter_element_visitor visit, void *user);
    int (*select_parent_w)(void *element, const char *selector, size_t length, unsigned depth, void **result);
    int (*select_parent_n)(void *element, const char *selector, size_t length, unsigned depth, void **result);
    int (*view_uid)(const xl_sciter_element_view *view, unsigned *result);
    int (*view_count)(const xl_sciter_element_view *view, unsigned *result);
    int (*view_tag)(const xl_sciter_element_view *view, void **data, size_t *length);
    int (*view_text)(const xl_sciter_element_view *view, void **data, size_t *length);
    int (*view_attribute)(const xl_sciter_element_view *view, const char *name, size_t name_length, void **data, size_t *length, int *present);
    int (*view_retain)(const xl_sciter_element_view *view, void **result);
    int (*create_element)(void *window, const char *tag, size_t tag_length, const char *text, size_t text_length, int has_text, void **result);
    int (*clone_element)(void *element, void **result);
    int (*insert_element)(void *element, void *parent, unsigned index);
    int (*detach_element)(void *element);
    int (*delete_element)(void *element);
    int (*create_text_node)(void *window, const char *text, size_t length, void **result);
    int (*create_comment_node)(void *window, const char *text, size_t length, void **result);
    int (*insert_node)(void *node, unsigned where, void *child);
    int (*remove_node)(void *node, int finalize);
    int (*class_name)(void *window, void **result, size_t *length);
    int (*graphics_caps)(void *window, unsigned *result);
    int (*update_window)(void *window);
    int (*type_name)(void *element, void **result, size_t *length);
    int (*combine_url)(void *element, const char *input, size_t size, unsigned capacity, void **result, size_t *length);
    int (*element_wrap)(void *element, SciterValue **result);
    int (*node_wrap)(void *node, SciterValue **result);
    int (*element_unwrap)(SciterValue *value, void **result);
    int (*node_unwrap)(SciterValue *value, void **result);
    int (*element_asset)(void *element, const char *name, size_t length, SciterValue **result);
    int (*element_expando)(void *element, int force, SciterValue **result);
    int (*view_expando)(void *window, SciterValue **result);
    int (*behavior_click)(void *element);
    int (*behavior_empty)(void *element, int *result);
    int (*behavior_get)(void *element, SciterValue **result);
    int (*behavior_set)(void *element, SciterValue *value);
    int (*control_type)(void *element, unsigned *result);
    int (*control_get)(void *element, SciterValue **result);
    int (*control_set)(void *element, SciterValue *value);
    int (*element_state)(void *element, unsigned *result);
    int (*element_set_state)(void *element, unsigned set, unsigned clear, int update);
    int (*element_visible)(void *element, int *result);
    int (*element_enabled)(void *element, int *result);
    int (*element_location)(void *element, unsigned area, xl_sciter_element_rect *result);
    int (*element_intrinsic_widths)(void *element, int *minimum, int *maximum);
    int (*element_intrinsic_height)(void *element, int for_width, int *result);
    int (*element_update)(void *element, int render_now);
    int (*element_refresh)(void *element, const xl_sciter_element_rect *area);
    int (*element_scroll_info)(void *element, xl_sciter_scroll_info *result);
    int (*element_set_scroll_position)(void *element, int x, int y, int smooth);
    int (*element_scroll_to_view)(void *element, unsigned flags);
    int (*element_set_capture)(void *element);
    int (*element_release_capture)(void *element);
    int (*element_native_window)(void *element, int root_window, void **result);
    int (*element_attach_window)(void *element, void *child);
    int (*get_highlighted)(void *window, void **result);
    int (*set_highlighted)(void *window, void *element);
    int (*element_image)(void *, void **);
    int (*text_open)(void *, const char *, size_t, const char *, size_t, int, void **);
    const SciterEventOperations *events;
};

struct SciterDomHandle {
    const SciterDomOperations *ops;
};

struct xl_sciter_element_view {
    const SciterDomOperations *ops;
    void *window;
    void *element;
};

struct SciterValue {
    const SciterOperations *ops;
};

struct xl_sciter_value_view {
    const SciterOperations *ops;
    void *window;
    const void *data;
};

struct xl_sciter_functor_call {
    const SciterOperations *ops;
    void *window;
    unsigned count;
    const xl_sciter_value_view *args;
    void *result;
};

struct SciterFunctorRelease {
    xl_sciter_functor_release callback;
    void *user;
    xl_sciter_functor_owner owner;
};

struct SciterOperations {
    void *(*open)(const char *, int, int);
    void (*close)(void *);
    int (*html)(void *, const char *);
    int (*eval)(void *, const char *, int *);
    void (*show)(void *);
    int (*pump)(void *, unsigned, unsigned *, int *);
    int (*run)(void *);
    int (*eval_value)(void *, const char *, size_t, SciterValue **);
    int (*new_value)(void *, SciterValue **);
    void (*value_close)(SciterValue *);
    int (*value_type)(SciterValue *, unsigned *, unsigned *);
    int (*value_int)(SciterValue *, int *);
    int (*value_int64)(SciterValue *, int64_t *);
    int (*value_float)(SciterValue *, double *);
    int (*value_text)(SciterValue *, void **, size_t *);
    int (*value_bytes)(SciterValue *, void **, size_t *);
    int (*value_set_bytes)(SciterValue *, const char *, size_t, unsigned);
    int (*value_count)(SciterValue *, int *);
    int (*value_item)(SciterValue *, int, SciterValue **);
    int (*value_key)(SciterValue *, int, SciterValue **);
    int (*value_isolate)(SciterValue *);
    int (*value_reset)(SciterValue *);
    int (*value_clone)(SciterValue *, SciterValue **);
    int (*value_compare)(SciterValue *, SciterValue *);
    int (*value_set_int)(SciterValue *, int, unsigned, unsigned);
    int (*value_set_int64)(SciterValue *, int64_t, unsigned, unsigned);
    int (*value_set_float)(SciterValue *, double, unsigned, unsigned);
    int (*value_set_text)(SciterValue *, const char *, size_t, unsigned);
    int (*value_set_item)(SciterValue *, int, SciterValue *);
    int (*value_lookup)(SciterValue *, SciterValue *, SciterValue **);
    int (*value_set_key)(SciterValue *, SciterValue *, SciterValue *);
    int (*value_to_string)(SciterValue *, unsigned);
    int64_t (*value_from_string)(SciterValue *, const char *, size_t, unsigned);
    int (*value_is_native_functor)(SciterValue *, int *);
    int (*value_invoke)(SciterValue *, SciterValue *, SciterValue *, const char *, size_t, bool, SciterValue **);
    int (*value_enumerate)(SciterValue *, xl_sciter_value_visitor, void *);
    int (*view_type)(const xl_sciter_value_view *, unsigned *, unsigned *);
    int (*view_int)(const xl_sciter_value_view *, int *);
    int (*view_int64)(const xl_sciter_value_view *, int64_t *);
    int (*view_float)(const xl_sciter_value_view *, double *);
    int (*view_text)(const xl_sciter_value_view *, void **, size_t *);
    int (*view_bytes)(const xl_sciter_value_view *, void **, size_t *);
    int (*view_count)(const xl_sciter_value_view *, int *);
    int (*view_copy)(const xl_sciter_value_view *, SciterValue **);
    int (*value_set_functor)(SciterValue *, xl_sciter_functor_invoke, void *, const xl_sciter_functor_owner *,
                             const SciterFunctorRelease *);
    int (*functor_set_int)(xl_sciter_functor_call *, int, unsigned, unsigned);
    int (*functor_set_int64)(xl_sciter_functor_call *, int64_t, unsigned, unsigned);
    int (*functor_set_float)(xl_sciter_functor_call *, double, unsigned, unsigned);
    int (*functor_set_text)(xl_sciter_functor_call *, const char *, size_t, unsigned);
    int (*functor_set_bytes)(xl_sciter_functor_call *, const char *, size_t, unsigned);
    int (*functor_set_value)(xl_sciter_functor_call *, SciterValue *);
    int (*load_file)(void *, const char *, size_t);
    int (*load_html)(void *, const char *, size_t, const char *, size_t, bool);
    int (*set_home_url)(void *, const char *, size_t);
    int (*master_css)(const char *, const char *, size_t, bool);
    int (*set_css)(void *, const char *, size_t, const char *, size_t, const char *, size_t, unsigned);
    int (*set_media_type)(void *, const char *, size_t);
    int (*set_media_vars)(void *, SciterValue *);
    int (*set_option)(void *, unsigned, uintptr_t, bool);
    int (*get_ppi)(void *, unsigned *, unsigned *);
    int (*min_width)(void *, unsigned *);
    int (*min_height)(void *, unsigned, unsigned *);
    int (*engine_version)(void *, xl_sciter_engine_version *);
    int (*debug)(void *, unsigned);
    int (*debug_status)(void *, unsigned *, uint64_t *, int *);
    int (*next_debug)(void *, unsigned *, unsigned *, void **, size_t *);
    int (*host_attached)(void *, int *);
    int (*atom)(void *, const char *, size_t, uint64_t *);
    int (*global_integers)(void *, const int *, int, const char *, size_t, bool);
    int (*atom_name)(void *, uint64_t, void **, size_t *);
    int (*set_variable)(void *, const char *, size_t, SciterValue *);
    int (*get_variable)(void *, const char *, size_t, SciterValue **);
    int (*script)(void *, void *, int, const char *, size_t, SciterValue *, SciterValue **);
    int (*get_state)(void *, intptr_t *);
    int (*set_state)(void *, unsigned, intptr_t *);
    int (*activate)(void *, bool, intptr_t *);
    int (*get_placement)(void *, xl_sciter_placement *);
    int (*set_placement)(void *, int, int, int, int, unsigned, intptr_t *);
    const SciterDomOperations *dom;
    int (*text_wrap)(void *, SciterText *, SciterValue **);
    int (*text_unwrap)(SciterValue *, void **);
    int (*graphic_wrap)(void *, SciterGraphic *, SciterPath *, SciterValue **);
    int (*graphic_unwrap)(SciterValue *, bool, void **);
    int (*image_open)(void *, int, unsigned, unsigned, unsigned, const char *, size_t, void **);
    int (*set_resource_handler)(void *, xl_sciter_resource_handler, void *, const xl_sciter_functor_owner *);
    int (*archive_open)(void *, const char *, size_t, SciterArchive **);
    int (*archive_item)(SciterArchive *, const char *, size_t, void **, size_t *);
    int (*archive_close)(SciterArchive *);
    int (*factory)(void *, bool, xl_sciter_factory_visitor, void *);
    void *(*open_child)(const char *, void *, int, int, bool);
    int (*render_d2d)(void *, void *);
    void *(*open_directx)(const char *, int, int, int);
    int (*paint_directx)(void *, void *, int, void **, size_t *);
    void *(*open_gtk_widget)(const char *, int, int);
    void *(*gtk_handle)(void *);
    int (*attach_gtk_preview)(void *);
};

extern const SciterOperations legacy_sciter;
extern const SciterOperations standard_sciter;
extern thread_local size_t sciter_active_callbacks;
