#include <stdlib.h>
#include <string.h>
#include <lexbor/html/html.h>
#include <lexbor/css/css.h>
#include <lexbor/selectors/selectors.h>

#include "xl_html5.h"

enum { invalid = -1, failed = -2, limit_hit = -3, max_output = 16 * 1024 * 1024 };

struct xl_html5_doc {
    lxb_html_document_t *html;
    lxb_dom_node_t **items;
    size_t count, capacity, limit;
    int error;
    char *out;
    size_t length, allocated;
};

void xl_html5_close(xl_html5_doc *doc) {
    if (!doc) return;
    if (doc->html) lxb_html_document_destroy(doc->html);
    free(doc->items);
    free(doc->out);
    free(doc);
}

int xl_html5_open(const char *html, xl_html5_doc **out) {
    *out = NULL;
    xl_html5_doc *doc = calloc(1, sizeof(*doc));
    if (!doc) return failed;
    doc->html = lxb_html_document_create();
    if (!doc->html ||
        lxb_html_document_parse(doc->html, (const lxb_char_t *)html, strlen(html)) != LXB_STATUS_OK) {
        xl_html5_close(doc);
        return failed;
    }
    *out = doc;
    return 0;
}

static lxb_status_t collect(lxb_dom_node_t *node, lxb_css_selector_specificity_t spec, void *ctx) {
    xl_html5_doc *doc = ctx;
    (void)spec;
    if (doc->limit && doc->count == doc->limit) {
        doc->error = limit_hit;
        return LXB_STATUS_STOP;
    }
    if (doc->count == doc->capacity) {
        size_t next = doc->capacity ? doc->capacity * 2 : 16;
        void *p = realloc(doc->items, next * sizeof(*doc->items));
        if (!p) {
            doc->error = failed;
            return LXB_STATUS_STOP;
        }
        doc->items = p;
        doc->capacity = next;
    }
    doc->items[doc->count++] = node;
    return doc->limit ? LXB_STATUS_OK : LXB_STATUS_STOP;
}

int xl_html5_select(xl_html5_doc *doc, xl_html5_node *root, const char *css, int limit) {
    if (limit < 0 || limit > 100000) return invalid;
    doc->count = 0;
    doc->limit = (size_t)limit;
    doc->error = 0;
    int result = failed;
    lxb_css_parser_t *parser = lxb_css_parser_create();
    lxb_selectors_t *selectors = NULL;
    lxb_css_selector_list_t *list = NULL;
    if (!parser || lxb_css_parser_init(parser, NULL) != LXB_STATUS_OK) goto done;
    list = lxb_css_selectors_parse(parser, (const lxb_char_t *)css, strlen(css));
    if (!list || parser->status != LXB_STATUS_OK) {
        result = invalid;
        goto done;
    }
    selectors = lxb_selectors_create();
    if (!selectors || lxb_selectors_init(selectors) != LXB_STATUS_OK) goto done;
    lxb_selectors_opt_set(selectors, LXB_SELECTORS_OPT_MATCH_FIRST);
    lxb_dom_node_t *base = root ? (lxb_dom_node_t *)root : lxb_dom_interface_node(doc->html);
    lxb_status_t status = lxb_selectors_find(selectors, base, list, collect, doc);
    if (doc->error) result = doc->error;
    else if (status == LXB_STATUS_OK || (!limit && doc->count)) result = (int)doc->count;
done:
    if (selectors) lxb_selectors_destroy(selectors, true);
    if (parser) lxb_css_parser_destroy(parser, true);
    if (list) lxb_css_selector_list_destroy_memory(list);
    return result;
}

// Pointers belong to the immutable document structure. No public operation detaches nodes.
xl_html5_node *xl_html5_at(xl_html5_doc *doc, int index) {
    if (index < 0 || (size_t)index >= doc->count) return NULL;
    return (xl_html5_node *)doc->items[index];
}

xl_html5_node *xl_html5_relative(xl_html5_node *node, int direction) {
    lxb_dom_node_t *n = (lxb_dom_node_t *)node;
    if (direction == 0) {
        n = n->parent;
        if (!n || n->type != LXB_DOM_NODE_TYPE_ELEMENT) return NULL;
    } else {
        n = direction == 1 ? n->first_child : n->next;
        while (n && n->type != LXB_DOM_NODE_TYPE_ELEMENT) n = n->next;
    }
    return (xl_html5_node *)n;
}

static lxb_status_t append(const lxb_char_t *text, size_t length, void *ctx) {
    xl_html5_doc *doc = ctx;
    if (length > max_output - doc->length) {
        doc->error = limit_hit;
        return LXB_STATUS_ERROR;
    }
    size_t need = doc->length + length + 1;
    if (need > doc->allocated) {
        size_t next = doc->allocated ? doc->allocated * 2 : 128;
        if (next < need) next = need;
        char *p = realloc(doc->out, next);
        if (!p) return LXB_STATUS_ERROR;
        doc->allocated = next;
        doc->out = p;
    }
    if (length) memcpy(doc->out + doc->length, text, length);
    doc->length += length;
    doc->out[doc->length] = 0;
    return LXB_STATUS_OK;
}

int xl_html5_read(xl_html5_doc *doc, xl_html5_node *node, int op, const char *name) {
    lxb_dom_node_t *n = node ? (lxb_dom_node_t *)node : lxb_dom_interface_node(doc->html);
    lxb_dom_element_t *el = lxb_dom_interface_element(n);
    const lxb_char_t *s = NULL;
    size_t length = 0;
    lxb_status_t status;
    doc->length = 0;
    doc->error = 0;
    if (op == 0) {
        s = lxb_dom_element_local_name(el, &length);
        status = append(s, length, doc);
    } else if (op == 1) {
        const lxb_char_t *key = (const lxb_char_t *)name;
        s = lxb_dom_element_get_attribute(el, key, strlen(name), &length);
        if (!s && !lxb_dom_element_has_attribute(el, key, strlen(name))) return 0;
        status = append(s, length, doc);
    } else if (op == 2) {
        lxb_char_t *text = lxb_dom_node_text_content(n, &length);
        if (!text) return failed;
        status = append(text, length, doc);
        lxb_dom_document_destroy_text(n->owner_document, text);
    } else if (op == 3) {
        status = lxb_html_serialize_deep_cb(n, append, doc);
    } else {
        status = lxb_html_serialize_tree_cb(n, append, doc);
    }
    if (doc->error) return doc->error;
    return status == LXB_STATUS_OK ? 1 : failed;
}

const char *xl_html5_result(xl_html5_doc *doc) { return doc->length ? doc->out : ""; }

int xl_html5_attr(xl_html5_node *node, const char *name, const char *value, int remove) {
    lxb_dom_element_t *el = lxb_dom_interface_element(node);
    const lxb_char_t *key = (const lxb_char_t *)name;
    if (remove) {
        if (!lxb_dom_element_has_attribute(el, key, strlen(name))) return 0;
        return lxb_dom_element_remove_attribute(el, key, strlen(name)) == LXB_STATUS_OK ? 1 : failed;
    }
    return lxb_dom_element_set_attribute(el, key, strlen(name), (const lxb_char_t *)value, strlen(value))
           ? 1 : failed;
}
