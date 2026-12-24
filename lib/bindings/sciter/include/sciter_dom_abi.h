#pragma once

#include "sciter_binding_abi.h"

#ifdef __cplusplus
extern "C" {
#endif

int xl_sciter_dom_root(void *window, void **result);
int xl_sciter_dom_focus(void *window, void **result);
int xl_sciter_dom_find(void *window, int x, int y, void **result);
int xl_sciter_dom_element_by_uid(void *window, unsigned uid, void **result);
void xl_sciter_dom_close(void *handle);
int xl_sciter_dom_element_count(void *element, unsigned *result);
int xl_sciter_dom_element_child(void *element, unsigned index, void **result);
int xl_sciter_dom_element_parent(void *element, void **result);
int xl_sciter_dom_element_index(void *element, unsigned *result);
int xl_sciter_dom_element_uid(void *element, unsigned *result);
int xl_sciter_dom_element_tag(void *element, void **data, size_t *length);
int xl_sciter_dom_element_text(void *element, void **data, size_t *length);
int xl_sciter_dom_element_set_text(void *element, const char *data, size_t length);
int xl_sciter_dom_element_as_node(void *element, void **result);
int xl_sciter_dom_node_as_element(void *node, void **result);
int xl_sciter_dom_node_type(void *node, unsigned *result);
int xl_sciter_dom_node_count(void *node, unsigned *result);
int xl_sciter_dom_node_child(void *node, unsigned index, void **result);
int xl_sciter_dom_node_first(void *node, void **result);
int xl_sciter_dom_node_last(void *node, void **result);
int xl_sciter_dom_node_next(void *node, void **result);
int xl_sciter_dom_node_previous(void *node, void **result);
int xl_sciter_dom_node_parent(void *node, void **result);
int xl_sciter_dom_node_text(void *node, void **data, size_t *length);
int xl_sciter_dom_node_set_text(void *node, const char *data, size_t length);
int xl_sciter_dom_get_html(void *element, int outer, void **data, size_t *length);
int xl_sciter_dom_set_html(void *element, const char *data, size_t length, unsigned where);
int xl_sciter_dom_attribute_count(void *element, unsigned *result);
int xl_sciter_dom_attribute_name(void *element, unsigned index, void **data, size_t *length, int *present);
int xl_sciter_dom_attribute_value(void *element, unsigned index, void **data, size_t *length, int *present);
int xl_sciter_dom_attribute(void *element, const char *name, size_t name_length, void **data, size_t *length, int *present);
int xl_sciter_dom_set_attribute(void *element, const char *name, size_t name_length, const char *value, size_t value_length, int has_value);
int xl_sciter_dom_clear_attributes(void *element);
int xl_sciter_dom_style(void *element, const char *name, size_t name_length, void **data, size_t *length, int *present);
int xl_sciter_dom_set_style(void *element, const char *name, size_t name_length, const char *value, size_t value_length, int has_value);

typedef struct xl_sciter_element_view xl_sciter_element_view;
/* The view is valid only for this callback. Return nonzero to stop selection. */
typedef int (*xl_sciter_element_visitor)(const xl_sciter_element_view *view, void *user);
typedef int (*xl_sciter_element_comparator)(const xl_sciter_element_view *first, const xl_sciter_element_view *second, void *user);
int xl_sciter_dom_sort(void *element, unsigned first, unsigned end, xl_sciter_element_comparator compare, void *user);
int xl_sciter_dom_show_popup(void *popup, void *anchor, unsigned placement);
int xl_sciter_dom_show_popup_at(void *popup, int x, int y, unsigned placement);
int xl_sciter_dom_hide_popup(void *element);
int xl_sciter_dom_swap(void *element, void *peer);
int xl_sciter_dom_select_w(void *element, const char *selector, size_t length, xl_sciter_element_visitor visit, void *user);
int xl_sciter_dom_select_n(void *element, const char *selector, size_t length, xl_sciter_element_visitor visit, void *user);
int xl_sciter_dom_select_parent_w(void *element, const char *selector, size_t length, unsigned depth, void **result);
int xl_sciter_dom_select_parent_n(void *element, const char *selector, size_t length, unsigned depth, void **result);
int xl_sciter_dom_view_uid(const xl_sciter_element_view *view, unsigned *result);
int xl_sciter_dom_view_count(const xl_sciter_element_view *view, unsigned *result);
int xl_sciter_dom_view_tag(const xl_sciter_element_view *view, void **data, size_t *length);
int xl_sciter_dom_view_text(const xl_sciter_element_view *view, void **data, size_t *length);
int xl_sciter_dom_view_attribute(const xl_sciter_element_view *view, const char *name, size_t name_length, void **data, size_t *length, int *present);
int xl_sciter_dom_view_retain(const xl_sciter_element_view *view, void **result);
int xl_sciter_dom_create_element(void *window, const char *tag, size_t tag_length, const char *text, size_t text_length, int has_text, void **result);
int xl_sciter_dom_clone_element(void *element, void **result);
int xl_sciter_dom_insert_element(void *element, void *parent, unsigned index);
int xl_sciter_dom_detach_element(void *element);
int xl_sciter_dom_delete_element(void *element);
int xl_sciter_dom_create_text_node(void *window, const char *text, size_t length, void **result);
int xl_sciter_dom_create_comment_node(void *window, const char *text, size_t length, void **result);
int xl_sciter_dom_insert_node(void *node, unsigned where, void *child);
int xl_sciter_dom_remove_node(void *node, int finalize);

typedef struct {
    int32_t left;
    int32_t top;
    int32_t right;
    int32_t bottom;
} xl_sciter_element_rect;

typedef struct {
    int32_t x;
    int32_t y;
    xl_sciter_element_rect viewport;
    int32_t contentWidth;
    int32_t contentHeight;
} xl_sciter_scroll_info;

int xl_sciter_engine_class_name(void *window, void **result, size_t *length);
int xl_sciter_graphics_caps(void *window, unsigned *result);
int xl_sciter_update_window(void *window);
int xl_sciter_dom_type_name(void *element, void **result, size_t *length);
int xl_sciter_dom_combine_url(void *element, const char *input, size_t size, unsigned capacity, void **result, size_t *length);
int xl_sciter_dom_wrap(void *source, int node, void **result);
int xl_sciter_dom_unwrap(void *source, int node, void **result);
int xl_sciter_dom_asset(void *element, const char *name, size_t length, void **result);
int xl_sciter_dom_expando(void *element, int force, void **result);
int xl_sciter_view_expando(void *opaque, void **result);
int xl_sciter_dom_behavior_click(void *element);
int xl_sciter_dom_behavior_empty(void *element, int *result);
int xl_sciter_dom_behavior_get(void *element, void **result);
int xl_sciter_dom_behavior_set(void *element, void *value);
int xl_sciter_dom_control_type(void *element, unsigned *result);
int xl_sciter_dom_control_get(void *element, void **result);
int xl_sciter_dom_control_set(void *element, void *source);
int xl_sciter_dom_element_state(void *element, unsigned *result);
int xl_sciter_dom_element_set_state(void *element, unsigned set, unsigned clear, int update);
int xl_sciter_dom_element_visible(void *element, int *result);
int xl_sciter_dom_element_enabled(void *element, int *result);
int xl_sciter_dom_element_location(void *element, unsigned area, xl_sciter_element_rect *result);
int xl_sciter_dom_element_intrinsic_widths(void *element, int *minimum, int *maximum);
int xl_sciter_dom_element_intrinsic_height(void *element, int for_width, int *result);
int xl_sciter_dom_element_update(void *element, int render_now);
int xl_sciter_dom_element_refresh(void *element, const xl_sciter_element_rect *area);
int xl_sciter_dom_element_scroll_info(void *element, xl_sciter_scroll_info *result);
int xl_sciter_dom_element_set_scroll_position(void *element, int x, int y, int smooth);
int xl_sciter_dom_element_scroll_to_view(void *element, unsigned flags);
int xl_sciter_dom_element_set_capture(void *element);
int xl_sciter_dom_element_release_capture(void *element);
int xl_sciter_dom_element_native_window(void *element, int root_window, void **result);
int xl_sciter_dom_element_attach_window(void *element, void *child);
int xl_sciter_dom_get_highlighted(void *window, void **result);
int xl_sciter_dom_set_highlighted(void *window, void *element);

#ifdef __cplusplus
}
#endif
