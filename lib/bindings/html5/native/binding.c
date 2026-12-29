#include <stdlib.h>
#include <string.h>
#include <lexbor/html/html.h>
#include <lexbor/html/tag.h>
#include <lexbor/css/css.h>
#include <lexbor/selectors/selectors.h>

#include "xl_html5.h"

enum { invalid = -1, failed = -2, limit_hit = -3, bad_edit = -4, max_output = 16 * 1024 * 1024 };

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

// These pointers borrow nodes from the document pool until the owner closes.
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

// Detached subtrees remain allocated in the document pool. Existing Element
// handles may still traverse them or attach them elsewhere in the same tree.
static int structural(lxb_dom_node_t *node) {
    return node->ns != LXB_NS_HTML || node->local_name == LXB_TAG_HTML ||
           node->local_name == LXB_TAG_HEAD || node->local_name == LXB_TAG_BODY ||
           node->local_name == LXB_TAG_FRAMESET;
}

static int accepts(lxb_dom_node_t *node, int text) {
    if (node->ns != LXB_NS_HTML || lxb_html_tag_is_void(node->local_name)) return 0;
    switch (node->local_name) {
        case LXB_TAG_HTML: case LXB_TAG_FRAMESET: case LXB_TAG_TEMPLATE:
        case LXB_TAG_SCRIPT: case LXB_TAG_STYLE: case LXB_TAG_IFRAME:
        case LXB_TAG_XMP: case LXB_TAG_NOEMBED: case LXB_TAG_NOFRAMES:
        case LXB_TAG_PLAINTEXT: case LXB_TAG_NOSCRIPT:
            return 0;
        case LXB_TAG_TEXTAREA: case LXB_TAG_TITLE:
            return text;
        default:
            return 1;
    }
}

int xl_html5_text(xl_html5_node *node, const char *value, int replace) {
    lxb_dom_node_t *parent = (lxb_dom_node_t *)node;
    if (!accepts(parent, 1)) return bad_edit;
    lxb_dom_text_t *text = NULL;
    if (*value) {
        text = lxb_dom_document_create_text_node(parent->owner_document,
                                                 (const lxb_char_t *)value, strlen(value));
        if (!text) return failed;
    }
    if (replace) {
        while (parent->first_child) lxb_dom_node_remove(parent->first_child);
    }
    if (text) lxb_dom_node_insert_child(parent, lxb_dom_interface_node(text));
    return 1;
}

int xl_html5_add(xl_html5_node *node, const char *tag, xl_html5_node **out) {
    *out = NULL;
    lxb_dom_node_t *parent = (lxb_dom_node_t *)node;
    if (!accepts(parent, 0)) return bad_edit;
    lxb_dom_element_t *element = lxb_dom_document_create_element(parent->owner_document,
                                         (const lxb_char_t *)tag, strlen(tag), NULL);
    if (!element) return failed;
    lxb_dom_node_t *child = lxb_dom_interface_node(element);
    if (structural(child) || child->local_name == LXB_TAG_SVG || child->local_name == LXB_TAG_MATH) {
        lxb_dom_document_destroy_element(element);
        return bad_edit;
    }
    lxb_dom_node_insert_child(parent, child);
    *out = (xl_html5_node *)child;
    return 1;
}

int xl_html5_move(xl_html5_node *target, xl_html5_node *node) {
    lxb_dom_node_t *child = (lxb_dom_node_t *)node;
    lxb_dom_node_t *parent = (lxb_dom_node_t *)target;
    if (structural(child)) return bad_edit;
    if (!parent) {
        if (!child->parent) return 0;
        lxb_dom_node_remove(child);
        return 1;
    }
    if (!accepts(parent, 0) || parent->owner_document != child->owner_document) return bad_edit;
    // The DOM pre-insertion check rejects cycles before detaching the node.
    return lxb_dom_node_append_child(parent, child) == LXB_DOM_EXCEPTION_OK ? 1 : bad_edit;
}

// Parse in the target's HTML context. Lexbor's inner_html_set destroys
// existing children, but the binding must keep their Element handles alive.
int xl_html5_fragment(xl_html5_node *node, const char *value, int position) {
    lxb_dom_node_t *element = (lxb_dom_node_t *)node;
    lxb_dom_node_t *parent = element;
    lxb_dom_node_t *before = NULL;
    switch (position) {
        case 0: // replace children
        case 3: // beforeend
            break;
        case 2: // afterbegin
            before = element->first_child;
            break;
        case 1: // beforebegin
        case 4: // afterend
            parent = element->parent;
            if (!parent || parent->type != LXB_DOM_NODE_TYPE_ELEMENT || structural(element)) return bad_edit;
            before = position == 1 ? element : element->next;
            break;
        default:
            return bad_edit;
    }
    if (!accepts(parent, 0)) return bad_edit;
    lxb_dom_node_t *fragment = lxb_html_document_parse_fragment(
        lxb_html_interface_document(parent->owner_document), lxb_dom_interface_element(parent),
        (const lxb_char_t *)value, strlen(value));
    if (!fragment) return failed;

    // The anchor stays fixed so mixed text, comments and elements retain order.
    if (position == 0) {
        while (parent->first_child) lxb_dom_node_remove(parent->first_child);
    }
    while (fragment->first_child) {
        lxb_dom_node_t *child = fragment->first_child;
        lxb_dom_node_remove(child);
        if (before) lxb_dom_node_insert_before(before, child);
        else lxb_dom_node_insert_child(parent, child);
    }
    lxb_dom_node_destroy(fragment);
    return 1;
}

// Template contents live in a separate document fragment. The ordinary
// Lexbor subtree importer does not visit them; do not discard them silently.
static int has_template(lxb_dom_node_t *root) {
    lxb_dom_node_t *node = root;
    for (;;) {
        if (node->type == LXB_DOM_NODE_TYPE_ELEMENT && node->ns == LXB_NS_HTML &&
            node->local_name == LXB_TAG_TEMPLATE) return 1;
        if (node->first_child) {
            node = node->first_child;
            continue;
        }
        while (node != root && !node->next) node = node->parent;
        if (node == root) return 0;
        node = node->next;
    }
}

int xl_html5_duplicate(xl_html5_node *target, xl_html5_node *source, int deep, xl_html5_node **out) {
    lxb_dom_node_t *parent = (lxb_dom_node_t *)target;
    lxb_dom_node_t *node = (lxb_dom_node_t *)source;
    *out = NULL;
    if (structural(node) || (parent && !accepts(parent, 0)) || (deep && has_template(node))) return bad_edit;
    lxb_dom_document_t *doc = parent ? parent->owner_document : node->owner_document;
    lxb_dom_node_t *result = lxb_dom_document_import_node(doc, node, deep != 0);
    if (!result) return failed;
    if (parent) lxb_dom_node_insert_child(parent, result);
    *out = (xl_html5_node *)result;
    return 1;
}
