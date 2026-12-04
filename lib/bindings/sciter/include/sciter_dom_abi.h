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

#ifdef __cplusplus
}
#endif
