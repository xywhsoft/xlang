#include "uid_internal.h"
#include "uid_scalar_controls.h"
#include "uid_hyperlink_fields.h"
#include "uid_scroll_controls.h"
#include "uid_tree_fields.h"
#include "uid_section_fields.h"
#include "uid_window_fields.h"
#include "uid_list_fields.h"
#include "uid_dock_fields.h"
#include "uid_display_fields.h"
#include "uid_canvas.h"
#include "uid_chart.h"
#include "uid_bar.h"
#include "uid_menu.h"
#include "uid_popup.h"
#include "uid_msgtip.h"
#include "uid_toast.h"
#include "uid_msgbox.h"
#include "uid_file_dialog.h"
#include "uid_navigation.h"
#include "uid_picker.h"
#include "uid_cascader.h"
#include "uid_combo.h"
#include "uid_selection.h"
#include "uid_panel.h"
#include "uid_label.h"
#include "uid_dock_layout.h"
#include "uid_message.h"
#include "uid_timeline.h"
#include "uid_property_grid.h"
#include "uid_terminal.h"
#include "uid_markdown.h"
#include "uid_code_edit.h"
#include "uid_game.h"
#include "uid_graph.h"
#include "uid_workflow.h"
#include "uid_layout.h"
#include "uid_common.h"
#include "uid_button.h"
#include "uid_input_fields.h"
#include "uid_table_fields.h"
#include "uid_table_edit.h"
#include <ctype.h>

uid_value uidString(const char *s) {
    return (uid_value){UID_STRING, 0, s ? s : ""};
}
uid_value uidNumber(double n) {
    return (uid_value){UID_NUMBER, n, NULL};
}
uid_value uidBool(int b) {
    return (uid_value){UID_BOOL, !!b, NULL};
}
uid_value uidColor(uint32_t c) {
    return (uid_value){UID_COLOR, (double)c, NULL};
}
uid_value uidArray(const char *json) {
    return (uid_value){UID_ARRAY, 0, json};
}
void uidFree(void *p) {
    free(p);
}
char *uid_dup(const char *s) {
    size_t n;
    char *p;
    if (!s)
        s = "";
    n = strlen(s) + 1;
    p = malloc(n);
    if (p)
        memcpy(p, s, n);
    return p;
}
int uid_fail(uid_context *c, int code, const char *s) {
    if (c)
        snprintf(c->error, sizeof(c->error), "%s", s ? s : "");
    return code;
}
const char *uidLastError(const uid_context *c) {
    return c ? c->error : "Invalid context";
}
int uidIdentifierValid(const char *s) {
    const unsigned char *p = (const unsigned char *)s;
    if (!p || !(*p == '_' || (*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z')) ||
        strlen(s) >= UID_ID_CAPACITY)
        return 0;
    for (++p; *p; ++p)
        if (!(*p == '_' || (*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') ||
              (*p >= '0' && *p <= '9')))
            return 0;
    return 1;
}
static int key_ok(const char *s) {
    return s && *s && strlen(s) < UID_ID_CAPACITY;
}
int uidGetPropertyAt(const uid_document *d, uid_id id, int index, const char **key,
                     uid_value *out) {
    uid_node_i *n = uid_node(d, id);
    if (!n || !key || !out || index < 0 || index >= n->property_count)
        return UID_NOT_FOUND;
    *key = n->properties[index].id;
    *out = n->properties[index].value;
    return UID_OK;
}
int uid_value_copy(uid_value *dst, const uid_value *src) {
    *dst = *src;
    if (src->kind == UID_STRING || src->kind == UID_ARRAY) {
        dst->text = uid_dup(src->text);
        if (!dst->text)
            return UID_ERROR;
    }
    return UID_OK;
}
void uid_value_clear(uid_value *v) {
    if (v->kind == UID_STRING || v->kind == UID_ARRAY)
        free((void *)v->text);
    memset(v, 0, sizeof(*v));
}
static void control_clear(uid_control_desc *d) {
    int i;
    uid_property_desc *p = (uid_property_desc *)d->properties;
    uid_event_desc *e = (uid_event_desc *)d->events;
    free((void *)d->id);
    free((void *)d->name);
    free((void *)d->name_prefix);
    free((void *)d->default_event);
    for (i = 0; p && i < d->property_count; ++i) {
        free((void *)p[i].id);
        free((void *)p[i].name);
        free((void *)p[i].category);
        free((void *)p[i].description);
        if (p[i].choices) {
            for (int choice = 0; choice < p[i].choice_count; ++choice)
                free((void *)p[i].choices[choice].name);
            free((void *)p[i].choices);
        }
        uid_value_clear(&p[i].initial);
    }
    for (i = 0; e && i < d->event_count; ++i) {
        free((void *)e[i].id);
        free((void *)e[i].name);
        free((void *)e[i].description);
    }
    free(p);
    free(e);
    memset(d, 0, sizeof(*d));
}
int uidContextCreate(uid_context **out) {
    if (!out)
        return UID_INVALID;
    *out = calloc(1, sizeof(**out));
    return *out ? UID_OK : UID_ERROR;
}
int uidContextDestroy(uid_context *c) {
    int i;
    if (!c)
        return UID_OK;
    if (c->documents || c->snapshots || c->views || c->callbacks)
        return uid_fail(c, UID_BUSY,
                        "Destroy documents, snapshots and editors before their context");
    for (i = 0; i < c->control_count; ++i) {
        control_clear(&c->controls[i]);
        if (c->adapters[i] && c->free_adapter)
            c->free_adapter(c->adapters[i]);
    }
    free(c);
    return UID_OK;
}
int uidControlCount(const uid_context *c) {
    return c ? c->control_count : 0;
}
const uid_control_desc *uidControlAt(const uid_context *c, int i) {
    return c && i >= 0 && i < c->control_count ? &c->controls[i] : NULL;
}
const uid_control_desc *uidFindControl(const uid_context *c, const char *type) {
    int i;
    if (!c || !type)
        return NULL;
    for (i = 0; i < c->control_count; ++i)
        if (!strcmp(c->controls[i].id, type))
            return &c->controls[i];
    return NULL;
}
const uid_property_desc *uidFindProperty(const uid_context *c, const char *type, const char *id) {
    const uid_control_desc *d = uidFindControl(c, type);
    int i;
    if (d && id)
        for (i = 0; i < d->property_count; ++i)
            if (!strcmp(d->properties[i].id, id))
                return &d->properties[i];
    return NULL;
}
const uid_event_desc *uidFindEvent(const uid_context *c, const char *type, const char *id) {
    const uid_control_desc *d = uidFindControl(c, type);
    int i;
    if (d && id)
        for (i = 0; i < d->event_count; ++i)
            if (!strcmp(d->events[i].id, id))
                return &d->events[i];
    return NULL;
}
int uidEventArgumentKind(const uid_event_desc *event, int index) {
    if (!event || index < 0 || index >= UID_MAX_EVENT_ARGS) return 0;
    return index ? event->additional_argument_kinds[index-1] : event->argument_kind;
}

int uidRegisterControl(uid_context *c, const uid_control_desc *d) {
    uid_control_desc t = {0};
    uid_property_desc *p;
    uid_event_desc *e;
    int i, j;
    if (!c || !d || d->size != sizeof(*d) || d->version != UID_API_VERSION || !key_ok(d->id) ||
        !uidIdentifierValid(d->name_prefix) || d->property_count < 0 ||
        d->property_count > UID_MAX_PROPERTIES || d->event_count < 0 ||
        d->event_count > UID_MAX_EVENTS || (!d->properties && d->property_count) ||
        (!d->events && d->event_count))
        return UID_INVALID;
    if (c->callbacks)
        return UID_BUSY;
    if (uidFindControl(c, d->id))
        return uid_fail(c, UID_CONFLICT, "A control type cannot be replaced while registered");
    if (c->control_count == UID_CONTROLS)
        return UID_LIMIT;
    for (i = 0; i < d->property_count; ++i) {
        const uid_property_desc *v = &d->properties[i];
        if (!key_ok(v->id) || v->initial.kind < UID_STRING || v->initial.kind > UID_ARRAY ||
            !isfinite(v->minimum) || !isfinite(v->maximum) || v->maximum < v->minimum)
            return UID_INVALID;
        if (v->choice_count < 0 || v->choice_count > UID_MAX_CHOICES ||
            (v->choice_count && (!v->choices || v->initial.kind != UID_NUMBER))) return UID_INVALID;
        int default_choice = !v->choice_count;
        for (j = 0; j < v->choice_count; ++j) {
            const uid_choice *choice = &v->choices[j];
            if (!choice->name || !*choice->name || choice->value < v->minimum || choice->value > v->maximum)
                return UID_INVALID;
            for (int previous = 0; previous < j; ++previous)
                if (v->choices[previous].value == choice->value) return UID_INVALID;
            if (choice->value == v->initial.number) default_choice = 1;
        }
        if (!default_choice) return UID_INVALID;
        if (v->initial.kind == UID_STRING) {
            if (v->initial.text && strlen(v->initial.text) > UID_MAX_TEXT)
                return UID_LIMIT;
        } else if (v->initial.kind == UID_ARRAY) {
            if (!uid_array_valid(v->initial.text))
                return UID_INVALID;
        } else if (!isfinite(v->initial.number) || v->initial.number < v->minimum ||
                   v->initial.number > v->maximum ||
                   (v->initial.kind == UID_BOOL && v->initial.number != 0 &&
                    v->initial.number != 1) ||
                   (v->initial.kind == UID_COLOR &&
                    (v->initial.number < 0 || v->initial.number > 4294967295.0 ||
                     floor(v->initial.number) != v->initial.number)))
            return UID_INVALID;
        for (j = 0; j < i; ++j)
            if (!strcmp(v->id, d->properties[j].id))
                return UID_INVALID;
    }
    for (i = 0; i < d->event_count; ++i) {
        if (!key_ok(d->events[i].id)) return UID_INVALID;
        int ended = 0;
        for (j = 0; j < UID_MAX_EVENT_ARGS; ++j) {
            int kind = uidEventArgumentKind(&d->events[i],j);
            if (kind < 0 || kind > UID_ARRAY || (ended && kind)) return UID_INVALID;
            ended = kind == 0;
        }
        for (j = 0; j < i; ++j)
            if (!strcmp(d->events[i].id, d->events[j].id))
                return UID_INVALID;
    }
    if (d->default_event && *d->default_event) {
        for (i = 0; i < d->event_count; ++i)
            if (!strcmp(d->default_event, d->events[i].id))
                break;
        if (i == d->event_count)
            return UID_INVALID;
    }
    t = *d;
    t.id = uid_dup(d->id);
    t.name = uid_dup(d->name);
    t.name_prefix = uid_dup(d->name_prefix);
    t.default_event = uid_dup(d->default_event);
    p = calloc((size_t)d->property_count + 1, sizeof(*p));
    e = calloc((size_t)d->event_count + 1, sizeof(*e));
    t.properties = p;
    t.events = e;
    if (!t.id || !t.name || !t.name_prefix || !t.default_event || !p || !e)
        goto fail;
    for (i = 0; i < d->property_count; ++i) {
        p[i] = d->properties[i];
        p[i].id = uid_dup(p[i].id);
        p[i].name = uid_dup(p[i].name);
        p[i].category = uid_dup(p[i].category);
        p[i].description = uid_dup(p[i].description);
        p[i].initial = (uid_value){0};
        p[i].choices = NULL;
        if (uid_value_copy(&p[i].initial, &d->properties[i].initial) || !p[i].id || !p[i].name ||
            !p[i].category || !p[i].description)
            goto fail;
        if (p[i].choice_count) {
            uid_choice *choices = calloc((size_t)p[i].choice_count, sizeof(*choices));
            if (!choices) goto fail;
            p[i].choices = choices;
            for (j = 0; j < p[i].choice_count; ++j) {
                choices[j].value = d->properties[i].choices[j].value;
                choices[j].name = uid_dup(d->properties[i].choices[j].name);
                if (!choices[j].name) goto fail;
            }
        }
    }
    for (i = 0; i < d->event_count; ++i) {
        e[i] = d->events[i];
        e[i].id = uid_dup(e[i].id);
        e[i].name = uid_dup(e[i].name);
        e[i].description = uid_dup(e[i].description);
        if (!e[i].id || !e[i].name || !e[i].description)
            goto fail;
    }
    c->controls[c->control_count++] = t;
    return UID_OK;
fail:
    control_clear(&t);
    return uid_fail(c, UID_ERROR, "Cannot allocate control metadata");
}
int uidSubscribe(uid_context *c, uid_notify_proc fn, void *u, uint64_t *token) {
    int i;
    if (!c || !fn || !token)
        return UID_INVALID;
    for (i = 0; i < 32; ++i)
        if (!c->observers[i].token) {
            c->observers[i].token = ++c->next_subscription;
            c->observers[i].fn = fn;
            c->observers[i].user = u;
            *token = c->observers[i].token;
            return UID_OK;
        }
    return UID_LIMIT;
}
void uidUnsubscribe(uid_context *c, uint64_t t) {
    int i;
    if (c)
        for (i = 0; i < 32; ++i)
            if (c->observers[i].token == t)
                memset(&c->observers[i], 0, sizeof(c->observers[i]));
}
void uid_notify(uid_document *d, const char *name) {
    uid_context *c = d->context;
    uint64_t tokens[32];
    uid_notice n;
    int i;
    if (d->snapshot || d->constructing)
        return;
    n = (uid_notice){
        d, d->id, d->revision, name, uidDocumentDirty(d), uidCanUndo(d), uidCanRedo(d)};
    for (i = 0; i < 32; ++i)
        tokens[i] = c->observers[i].token;
    ++c->callbacks;
    for (i = 0; i < 32; ++i)
        if (tokens[i] && c->observers[i].token == tokens[i])
            c->observers[i].fn(&n, c->observers[i].user);
    --c->callbacks;
}
uid_node_i *uid_node(const uid_document *d, uid_id id) {
    int i;
    if (d)
        for (i = 0; i < d->count; ++i)
            if (d->nodes[i].id == id)
                return &d->nodes[i];
    return NULL;
}
static void node_clear(uid_node_i *n) {
    int j;
    for (j = 0; n->properties && j < n->property_count; ++j)
        uid_value_clear(&n->properties[j].value);
    free(n->properties);
    memset(n, 0, sizeof(*n));
}
void uid_clear_nodes(uid_document *d) {
    int i;
    for (i = 0; d->nodes && i < d->count; ++i)
        node_clear(&d->nodes[i]);
    free(d->nodes);
    d->nodes = NULL;
    d->count = 0;
}
static void history_clear(uid_history_i *h, int *n) {
    while (*n) {
        --*n;
        free(h[*n].replaced);
        memset(&h[*n], 0, sizeof(*h));
    }
}
static void history_push(uid_history_i *h, int *n, uid_history_i v) {
    size_t bytes = v.before_size + v.after_size + 1;
    int i;
    for (i = 0; i < *n; ++i)
        bytes += h[i].before_size + h[i].after_size + 1;
    while (*n && (*n >= UID_HISTORY || bytes > UID_HISTORY_BYTES)) {
        bytes -= h[0].before_size + h[0].after_size + 1;
        free(h[0].replaced);
        memmove(h, h + 1, (size_t)(--*n) * sizeof(*h));
    }
    h[(*n)++] = v;
}
static int history_capture(uid_history_i *entry, const char *before, size_t before_size,
                           const char *after, size_t after_size) {
    size_t shared = before_size < after_size ? before_size : after_size;
    size_t prefix = 0, suffix = 0;
    while (prefix < shared && before[prefix] == after[prefix])
        ++prefix;
    while (suffix < shared - prefix && before[before_size - suffix - 1] == after[after_size - suffix - 1])
        ++suffix;
    size_t removed = before_size - prefix - suffix;
    size_t inserted = after_size - prefix - suffix;
    char *replaced = malloc(removed + inserted + 1);
    if (!replaced)
        return UID_ERROR;
    memcpy(replaced, before + prefix, removed);
    memcpy(replaced + removed, after + prefix, inserted);
    *entry = (uid_history_i){replaced, prefix, removed, inserted};
    return UID_OK;
}
static void document_release(uid_document *d) {
    uid_clear_nodes(d);
    history_clear(d->undo, &d->undo_count);
    history_clear(d->redo, &d->redo_count);
    free(d->clean);
    free(d->before);
    free(d->history_text);
    --d->context->documents;
    free(d);
}
int uidDocumentDestroy(uid_document *d) {
    if (!d)
        return UID_OK;
    if (d->snapshot)
        return UID_INVALID;
    if (d->views || d->context->callbacks)
        return UID_BUSY;
    document_release(d);
    return UID_OK;
}
uint64_t uidDocumentId(const uid_document *d) {
    return d ? d->id : 0;
}
uint64_t uidDocumentRevision(const uid_document *d) {
    return d ? d->revision : 0;
}
uid_id uidDocumentRoot(const uid_document *d) {
    return d && d->count ? d->nodes[0].id : 0;
}
int uidNodeCount(const uid_document *d) {
    return d ? d->count : 0;
}
static int node_info(const uid_node_i *n, uid_node_info *out) {
    if (!n || !out)
        return UID_NOT_FOUND;
    *out = (uid_node_info){n->id,   n->parent,         n->type,         n->name,
                           n->slot, n->property_count, n->binding_count};
    return UID_OK;
}
int uidNodeAt(const uid_document *d, int i, uid_node_info *out) {
    return node_info(d && i >= 0 && i < d->count ? &d->nodes[i] : NULL, out);
}
int uidNodeGet(const uid_document *d, uid_id id, uid_node_info *out) {
    return node_info(uid_node(d, id), out);
}
uid_id uidNodeFindName(const uid_document *d, const char *s) {
    int i;
    if (d && s)
        for (i = 0; i < d->count; ++i)
            if (!strcmp(s, d->nodes[i].name))
                return d->nodes[i].id;
    return 0;
}
static int legacyTextColorAlias(const char *type,const char *key)
{
    if (!strcmp(type,"xui.panel")) return !strcmp(key,"appearance.titleColor");
    return !strcmp(key,"appearance.textColor") &&
        (!strcmp(type,"xui.button") || !strcmp(type,"xui.checkbox") || !strcmp(type,"xui.label"));
}

int uidGetProperty(const uid_document *d, uid_id id, const char *key, uid_value *out) {
    uid_node_i *n = uid_node(d, id);
    const uid_property_desc *p;
    int i;
    if (!n || !key || !out)
        return UID_NOT_FOUND;
    if (legacyTextColorAlias(n->type,key)) key="textColor";
    if (!strcmp(key, "name")) {
        *out = uidString(n->name);
        return UID_OK;
    }
    if (uidLayoutIsSlot(key)) {
        int index;
        if (uidLayoutSlotIndex(d,id,key,&index)) {
            *out=uidNumber(index);
            return UID_OK;
        }
    }
    if (!strcmp(key,"data.pageCount") && uidSectionKind(n->type)==UID_SECTION_CAROUSEL) {
        uid_sections pages;
        int result=uidSectionsGet(d,id,UID_SECTION_CAROUSEL,&pages);
        if (result) return result;
        *out=uidNumber(pages.count);
        uidSectionsClear(&pages);
        return UID_OK;
    }
    for (i = 0; i < n->property_count; ++i)
        if (!strcmp(key, n->properties[i].id)) {
            *out = n->properties[i].value;
            return UID_OK;
        }
    if (!strcmp(n->type,"xui.input") && !strcmp(key,"appearance.textColor"))
        return uidGetProperty(d,id,"textColor",out);
    if (!strcmp(n->type,"xui.checkbox") && uidCheckboxLegacyDefault(key,out)) return UID_OK;
    if (!strcmp(n->type,"xui.panel") && uidPanelLegacyDefault(key,out)) return UID_OK;
    p = uidFindProperty(d->context, n->type, key);
    if (p) {
        *out = p->initial;
        return UID_OK;
    }
    return UID_NOT_FOUND;
}
double uid_num(const uid_document *d, uid_id id, const char *key, double v) {
    uid_value x;
    if (uidGetProperty(d, id, key, &x) || x.kind == UID_STRING || x.kind == UID_ARRAY || !isfinite(x.number))
        return v;
    /* Unknown extension data stays lossless, but is never blindly converted
       into platform integer geometry by the placeholder renderer. */
    if ((!strcmp(key, "x") || !strcmp(key, "y")) && (x.number < -8192 || x.number > 8192))
        return v;
    if (!strcmp(key, "width") || !strcmp(key, "height")) {
        int minimum = id == uidDocumentRoot(d) ? UID_MIN_FORM_SIZE : UID_MIN_CONTROL_SIZE;
        if (x.number < minimum || x.number > 4096) return v;
    }
    if (!strcmp(key, "fontSize") && (x.number < 10 || x.number > 96))
        return v;
    return x.number;
}
const char *uid_text(const uid_document *d, uid_id id, const char *key, const char *v) {
    uid_value x;
    return uidGetProperty(d, id, key, &x) == UID_OK && x.kind == UID_STRING ? x.text : v;
}
int uidGetBinding(const uid_document *d, uid_id id, const char *event, uid_binding *out) {
    uid_node_i *n = uid_node(d, id);
    int i;
    if (!n || !event || !out)
        return UID_INVALID;
    memset(out, 0, sizeof(*out));
    for (i = 0; i < n->binding_count; ++i)
        if (!strcmp(n->bindings[i].event_id, event)) {
            *out = n->bindings[i];
            return UID_OK;
        }
    return UID_NOT_FOUND;
}
int uidGetBindingAt(const uid_document *d, uid_id id, int i, uid_binding *out) {
    uid_node_i *n = uid_node(d, id);
    if (!n || !out || i < 0 || i >= n->binding_count)
        return UID_NOT_FOUND;
    *out = n->bindings[i];
    return UID_OK;
}
static int writable(uid_document *d) {
    if (!d || d->snapshot)
        return UID_INVALID;
    if (d->context->callbacks)
        return uid_fail(d->context, UID_BUSY,
                        "Document mutation from a notification or validator is not allowed");
    return UID_OK;
}
int uidBegin(uid_document *d, const char *name) {
    int r = writable(d);
    if (r)
        return r;
    if (d->before)
        return UID_BUSY;
    r = uidDocumentSerialize(d, &d->before, NULL);
    if (!r)
        snprintf(d->command, sizeof(d->command), "%s", name ? name : "Edit");
    return r;
}
int uidCommit(uid_document *d) {
    char *after = NULL;
    size_t after_size;
    int r = writable(d);
    if (r)
        return r;
    if (!d->before)
        return UID_INVALID;
    r = uidDocumentSerialize(d, &after, &after_size);
    if (r)
        return r;
    if (!strcmp(after, d->before)) {
        free(after);
        free(d->before);
        d->before = NULL;
        return UID_OK;
    }
    /* Parsing can normalize JSON arrays. Keep the exact checkpoint used by
       the adjacent history entries when an edit follows undo or redo. */
    const char *checkpoint = d->history_text ? d->history_text : d->before;
    size_t checkpoint_size = d->history_text ? d->history_size : strlen(d->before);
    uid_history_i entry;
    r = history_capture(&entry, checkpoint, checkpoint_size, after, after_size);
    if (r) {
        free(after);
        return r;
    }
    history_clear(d->redo, &d->redo_count);
    history_push(d->undo, &d->undo_count, entry);
    free(d->history_text);
    d->history_text = after;
    d->history_size = after_size;
    free(d->before);
    d->before = NULL;
    ++d->revision;
    uid_notify(d, d->command);
    return UID_OK;
}
int uidCancel(uid_document *d) {
    char *before;
    int r = writable(d);
    if (r)
        return r;
    if (!d->before)
        return UID_INVALID;
    before = d->before;
    r = uid_parse(d, before, strlen(before));
    if (!r) {
        d->before = NULL;
        free(before);
    }
    return r;
}
static int finish(uid_document *d, int own, int result) {
    if (!own)
        return result;
    if (result) {
        int r = uidCancel(d);
        return r ? r : result;
    }
    result = uidCommit(d);
    if (result)
        uidCancel(d);
    return result;
}
int uidValidateProperty(const uid_document *d, uid_id id, const char *key, const uid_value *v) {
    uid_node_i *n = uid_node(d, id);
    const uid_property_desc *p;
    uid_id other;
    int r = UID_OK;
    if (!n || !key || !v)
        return UID_INVALID;
    if (!strcmp(key, "name")) {
        if (v->kind != UID_STRING || !uidIdentifierValid(v->text))
            return uid_fail(d->context, UID_INVALID,
                            "Name must be an identifier of at most 63 ASCII characters");
        other = uidNodeFindName(d, v->text);
        return other && other != id
                   ? uid_fail(d->context, UID_CONFLICT, "A control with this name already exists")
                   : UID_OK;
    }
    p = uidFindProperty(d->context, n->type, key);
    if (!p)
        return uid_fail(d->context, UID_UNSUPPORTED, "This property is not registered");
    if (p->flags & UID_READONLY)
        return UID_INVALID;
    if (v->kind != p->initial.kind)
        return uid_fail(d->context, UID_INVALID, "Property value has the wrong type");
    if (v->kind == UID_STRING) {
        if (!v->text || strlen(v->text) > UID_MAX_TEXT)
            return UID_LIMIT;
    } else if (v->kind == UID_ARRAY) {
        if (!uid_array_valid(v->text))
            return UID_INVALID;
    } else if (!isfinite(v->number) || v->number < p->minimum || v->number > p->maximum ||
               (v->kind == UID_BOOL && v->number != 0 && v->number != 1) ||
               ((v->kind == UID_COLOR || (p->flags & UID_INTEGER)) && trunc(v->number) != v->number))
        return uid_fail(d->context, UID_INVALID, "Property value is outside its allowed range");
    if (!uid_choice_valid(p, v->number))
        return uid_fail(d->context, UID_INVALID, "Property value is not a supported choice");
    if (uidLayoutIsSlot(key) && uidLayoutValidateSlot(d,id,key,(int)v->number)!=UID_OK)
        return uid_fail(d->context,UID_INVALID,"该索引没有对应的父容器位置");
    if (p->validate) {
        ++d->context->callbacks;
        r = p->validate(d, id, v, p->user);
        --d->context->callbacks;
    }
    return r;
}
static int resize_carousel(uid_document *document, uid_id id, int count)
{
    uid_sections pages;
    int result=uidSectionsGet(document,id,UID_SECTION_CAROUSEL,&pages);
    if (result) return result;
    while (pages.count>count) {
        free(pages.items[--pages.count].title);
        free(pages.items[pages.count].icon);
    }
    while (pages.count<count) {
        int id=1;
        while (uidSectionIndex(&pages,id)>=0) ++id;
        char name[48];
        snprintf(name,sizeof(name),"页面 %d",pages.count+1);
        uid_section page={.id=id,.enabled=1,.title=uid_dup(name)};
        if (!page.title) { result=UID_ERROR; break; }
        pages.items[pages.count++]=page;
    }
    char *json=NULL;
    if (!result) result=uidSectionsWrite(&pages,UID_SECTION_CAROUSEL,&json);
    if (!result) result=uidSetProperty(document,id,uidSectionProperty(UID_SECTION_CAROUSEL),uidArray(json));
    uidFree(json);
    uidSectionsClear(&pages);
    return result;
}

int uidSetProperty(uid_document *d, uid_id id, const char *key, uid_value v) {
    uid_node_i *n;
    uid_prop_i *p;
    uid_value copy;
    int i, own, r = writable(d);
    if (r)
        return r;
    r = uidValidateProperty(d, id, key, &v);
    if (r)
        return r;
    if (!strcmp(key, "name"))
        return uidRenameNode(d, id, v.text);
    if (uidLayoutIsSlot(key))
        return uidLayoutMoveSlot(d,id,key,(int)v.number);
    if (!strcmp(key,"data.pageCount") && uidSectionKind(uid_node(d,id)->type)==UID_SECTION_CAROUSEL)
        return resize_carousel(d,id,(int)v.number);
    if (!strcmp(key,"windows") && uidDockHasLayout(d,id)) {
        char *layout=NULL,*windows=NULL;
        r=uidDockReconcileWindows(d,id,v.text,&layout,&windows);
        if (!r) {
            const uid_change changes[]={
                {id,UID_DOCK_LAYOUT_KEY,uidArray("[]")},{id,key,uidArray(windows)},{id,UID_DOCK_LAYOUT_KEY,uidArray(layout)}
            };
            r=uidSetProperties(d,changes,(int)(sizeof(changes)/sizeof(*changes)));
        }
        uidFree(layout);
        uidFree(windows);
        return r;
    }
    if (legacyTextColorAlias(uid_node(d,id)->type,key)) key="textColor";
    own = !d->before;
    if (own && (r = uidBegin(d, "Edit property")))
        return r;
    n = uid_node(d, id);
    for (i = 0; i < n->property_count; ++i)
        if (!strcmp(key, n->properties[i].id))
            break;
    if (i == n->property_count) {
        if (i >= UID_MAX_PROPERTIES)
            return finish(d, own, UID_LIMIT);
        p = realloc(n->properties, (size_t)(i + 1) * sizeof(*p));
        if (!p)
            return finish(d, own, UID_ERROR);
        n->properties = p;
        memset(&p[i], 0, sizeof(*p));
        snprintf(p[i].id, sizeof(p[i].id), "%s", key);
        ++n->property_count;
    }
    r = uid_value_copy(&copy, &v);
    if (!r) {
        uid_value_clear(&n->properties[i].value);
        n->properties[i].value = copy;
    }
    return finish(d, own, r);
}
int uidSetProperties(uid_document *d, const uid_change *changes, int count) {
    int i, r, own;
    if (!d || !changes || count < 0 || count > UID_MAX_NODES * UID_MAX_PROPERTIES)
        return UID_INVALID;
    own = !d->before;
    if (own && (r = uidBegin(d, "Edit selection")))
        return r;
    for (i = 0; i < count; ++i)
        if ((r = uidValidateProperty(d, changes[i].node, changes[i].property, &changes[i].value)))
            return finish(d, own, r);
    for (i = 0; i < count; ++i)
        if ((r = uidSetProperty(d, changes[i].node, changes[i].property, changes[i].value)))
            return finish(d, own, r);
    return finish(d, own, UID_OK);
}
int uidResetProperty(uid_document *d, uid_id id, const char *key) {
    uid_node_i *n = uid_node(d, id);
    int button=n && !strcmp(n->type,"xui.button");
    int input=n && uidInputKind(n->type)==UID_INPUT_SINGLE;
    if (n && key && legacyTextColorAlias(n->type,key)) key="textColor";
    const uid_property_desc *p = n ? uidFindProperty(d->context, n->type, key) : NULL;
    if (p && ((uidLayoutIsProperty(key) && !uidLayoutIsSlot(key)) || uidCommonIsProperty(key) ||
              (button && uidButtonIsProperty(key)) ||
              (input && uidSingleInputIsProperty(key)))) {
        int result=writable(d);
        if (result) return result;
        int resetSelection=input && (!strcmp(key,"value.selectionStart") || !strcmp(key,"value.selectionEnd"));
        int own=0;
        for (int i=n->property_count-1;i>=0;--i) {
            const char *current=n->properties[i].id;
            if (strcmp(current,key) && !(resetSelection &&
                (!strcmp(current,"value.selectionStart") || !strcmp(current,"value.selectionEnd")))) continue;
            if (!d->before) {
                result=uidBegin(d,"Reset property");
                if (result) return result;
                own=1;
            }
            uid_value_clear(&n->properties[i].value);
            --n->property_count;
            memmove(&n->properties[i],&n->properties[i+1],(size_t)(n->property_count-i)*sizeof(*n->properties));
            if (!resetSelection) break;
        }
        return finish(d,own,UID_OK);
    }
    if (p && uidMenuKind(n->type)) {
        int linked=0;
        for (int i=0;i<UID_MENU_PARTS;++i) linked|=!strcmp(key,uidMenuKeys[i]);
        if (linked) {
            uid_change changes[UID_MENU_PARTS+2];
            int count=0;
            for (int i=0;i<UID_MENU_PARTS;++i) {
                const uid_property_desc *part=uidFindProperty(d->context,n->type,uidMenuKeys[i]);
                if (part) changes[count++]=(uid_change){id,part->id,part->initial};
            }
            const char *const indices[]={"data.hoverIndex","data.openIndex"};
            for (int i=0;i<2;++i) {
                const uid_property_desc *index=uidFindProperty(d->context,n->type,indices[i]);
                if (index) changes[count++]=(uid_change){id,index->id,index->initial};
            }
            return uidSetProperties(d,changes,count);
        }
    }
    return p && strcmp(key, "name") ? uidSetProperty(d, id, key, p->initial) : UID_INVALID;
}
int uidRenameNode(uid_document *d, uid_id id, const char *name) {
    int own, r = writable(d);
    uid_value v = uidString(name);
    if (r)
        return r;
    r = uidValidateProperty(d, id, "name", &v);
    if (r)
        return r;
    own = !d->before;
    if (own && (r = uidBegin(d, "Rename control")))
        return r;
    snprintf(uid_node(d, id)->name, UID_ID_CAPACITY, "%s", name);
    return finish(d, own, UID_OK);
}
static int slot_id(const char *slot, const char *prefix) {
    size_t length = strlen(prefix);
    if (!slot || strncmp(slot, prefix, length)) return 0;
    slot += length;
    if (*slot < '1' || *slot > '9') return 0;
    int id = 0;
    while (*slot >= '0' && *slot <= '9') {
        int digit = *slot++ - '0';
        if (id > (INT32_MAX - digit) / 10) return 0;
        id = id * 10 + digit;
    }
    return *slot ? 0 : id;
}

int uidDockSlotId(const char *slot) { return slot_id(slot, "window_"); }

uid_dock_bounds uidDockFloatBounds(const uid_dock_window *window) {
    if (!window->has_bounds) return (uid_dock_bounds){80,70,260,180};
    return (uid_dock_bounds){window->float_x,window->float_y,window->float_width,window->float_height};
}

void uidDockPlan(const uid_dock_windows *windows, uid_dock_plan *plan) {
    int first[UID_DOCK_REGIONS] = {-1,-1,-1,-1,-1};
    int seed = -1;
    for (int i=0; i<windows->count; ++i) {
        const uid_dock_window *window=&windows->items[i];
        if (window->state >= UID_DOCK_FLOATING) continue;
        if (seed<0) seed=i;
        if (!window->side) { seed=i; break; }
    }
    if (seed>=0) plan->order[0]=seed;
    for (int i=0, next=seed>=0; i<windows->count; ++i)
        if (i!=seed) plan->order[next++]=i;
    for (int step=0; step<windows->count; ++step) {
        int i=plan->order[step];
        const uid_dock_window *window=&windows->items[i];
        int region=window->region;
        int side=i==seed ? 0 : window->side;
        int pane=-1;
        for (int j=0; window->pane && j<step; ++j) {
            int prior=plan->order[j];
            const char *name=windows->items[prior].pane;
            if (name && !_stricmp(name,window->pane)) { pane=plan->pane[prior]; break; }
        }
        if (pane<0 && !side) pane=first[region];
        plan->pane[i]=pane>=0 ? pane : i;
        plan->side[i]=side;
        if (pane<0 && (first[region]<0 || side==UID_DOCK_LEFT || side==UID_DOCK_TOP)) first[region]=i;
    }
}

void uidDockActivate(uid_dock_windows *windows, int index) {
    uid_dock_plan plan;
    uidDockPlan(windows,&plan);
    for (int i=0; i<windows->count; ++i)
        if (plan.pane[i]==plan.pane[index]) windows->items[i].active=i==index;
}

int uidDockWindowHasChildren(const uid_document *document, uid_id parent, int window) {
    for (int i=0; i<uidNodeCount(document); ++i) {
        uid_node_info child;
        if (uidNodeAt(document,i,&child)==UID_OK && child.parent==parent && uidDockSlotId(child.slot)==window)
            return 1;
    }
    return 0;
}

int uidDockWindowIndex(const uid_dock_windows *windows,int window) {
    for (int i=0;i<windows->count;++i)
        if (windows->items[i].id==window) return i;
    return -1;
}

int uidDockApplyWindows(uid_document *document,uid_id parent,const char *json,
                        const uid_dock_window_move *moves,int move_count) {
    int result=writable(document);
    if (result!=UID_OK) return result;
    const uid_node_i *dock=uid_node(document,parent);
    if (!dock || strcmp(dock->type,"xui.dockPanel") || !json || move_count<0 ||
        move_count>UID_MAX_DOCK_WINDOWS || (move_count && !moves)) return UID_INVALID;
    if (!move_count) return uidSetProperty(document,parent,"windows",uidArray(json));

    uid_dock_windows windows;
    result=uidDockWindowsRead(json,&windows);
    for (int i=0; result==UID_OK && i<move_count; ++i) {
        const uid_dock_window_move *move=&moves[i];
        if (move->from<=0 || uidDockWindowIndex(&windows,move->from)>=0 ||
            uidDockWindowIndex(&windows,move->to)<0 ||
            !uidDockWindowHasChildren(document,parent,move->from)) result=UID_INVALID;
        for (int j=0; result==UID_OK && j<i; ++j)
            if (moves[j].from==move->from) result=UID_INVALID;
    }
    uidDockWindowsClear(&windows);
    if (result!=UID_OK) return result;
    result=uidBegin(document,"Move controls and remove dock windows");
    if (result!=UID_OK) return result;
    for (int i=0;i<document->count;++i) {
        uid_node_i *child=&document->nodes[i];
        if (child->parent!=parent) continue;
        int window=uidDockSlotId(child->slot);
        for (int j=0;j<move_count;++j) {
            if (moves[j].from!=window) continue;
            /* A destination added in this same edit becomes valid with the new records. */
            snprintf(child->slot,sizeof(child->slot),"window_%d",moves[j].to);
            break;
        }
    }
    result=uidSetProperty(document,parent,"windows",uidArray(json));
    return finish(document,1,result);
}

int uidSplitPaneId(const char *slot) { return slot_id(slot, "pane"); }
int uidSectionSlotId(const char *slot) { return slot_id(slot, "section_"); }

int uidApplyContainerSlots(uid_document *d, uid_id parent, const uid_change *changes, int count,
                           const uid_slot_move *moves, int move_count) {
    const uid_node_i *owner=uid_node(d,parent);
    int split=owner && !strcmp(owner->type,"xui.splitLayout");
    int kind=owner ? uidSectionKind(owner->type) : UID_SECTION_NONE;
    if ((!split && !kind) || !changes || count<1 || count>2 ||
        !moves || move_count<0 || move_count>UID_MAX_TABS_PAGES) return UID_INVALID;
    int moving=0;
    for (int i=0;i<move_count;++i) moving|=moves[i].from!=moves[i].to;
    if (!moving) return uidSetProperties(d,changes,count);
    const char *slots=split ? "panes" : uidSectionProperty(kind);
    int has_slots=0;
    for (int i=0;i<count;++i) {
        if (changes[i].node!=parent || !changes[i].property) return UID_INVALID;
        has_slots|=!strcmp(changes[i].property,slots);
    }
    if (!has_slots) return UID_INVALID;

    int result=uidBegin(d,"Move controls and delete container slots");
    if (result) return result;
    for (int i=0;i<d->count;++i) {
        uid_node_i *child=&d->nodes[i];
        if (child->parent!=parent) continue;
        int id=split ? uidSplitPaneId(child->slot) : uidSectionSlotId(child->slot);
        for (int j=0;j<move_count;++j) {
            if (moves[j].from!=id || moves[j].to==id) continue;
            /* The new collection validates these slots after the staged moves. */
            snprintf(child->slot,sizeof(child->slot),split ? "pane%d" : "section_%d",moves[j].to);
            break;
        }
    }
    return finish(d,1,uidSetProperties(d,changes,count));
}

int uidSectionKind(const char *control) {
    if (!strcmp(control,"xui.tabs")) return UID_SECTION_TABS;
    if (!strcmp(control,"xui.accordion")) return UID_SECTION_ACCORDION;
    if (!strcmp(control,"xui.carousel")) return UID_SECTION_CAROUSEL;
    return UID_SECTION_NONE;
}

const char *uidSectionProperty(int kind) {
    if (kind==UID_SECTION_CAROUSEL) return "data.carouselPages";
    return kind==UID_SECTION_TABS ? "pages" : "sections";
}

xui_rect_t uidTabIconSource(const uid_section *page) {
    /* UIDesign parses crop fields as float before assigning them to the
       native integer-pixel rectangle. Retain the original inputs in the form. */
    const float x=(float)page->icon_x, y=(float)page->icon_y;
    const float width=(float)page->icon_width, height=(float)page->icon_height;
    if (!(x>=-XUI_LAYOUT_UNBOUNDED && x<=XUI_LAYOUT_UNBOUNDED &&
          y>=-XUI_LAYOUT_UNBOUNDED && y<=XUI_LAYOUT_UNBOUNDED &&
          width>=1 && width<=XUI_LAYOUT_UNBOUNDED && height>=1 && height<=XUI_LAYOUT_UNBOUNDED))
        return (xui_rect_t){0};
    return (xui_rect_t){(int)x,(int)y,(int)width,(int)height};
}

int uidSectionsGet(const uid_document *d, uid_id id, int kind, uid_sections *out) {
    *out=(uid_sections){0};
    uid_value value;
    int result=uidGetProperty(d,id,uidSectionProperty(kind),&value);
    return result==UID_OK ? uidSectionsRead(value.text,kind,out) : result;
}

double uidSectionContentHeight(const uid_document *d, uid_id parent, int id) {
    double height=0;
    for (int i=0; i<d->count; ++i) {
        const uid_node_i *node=&d->nodes[i];
        if (node->parent==parent && uidSectionSlotId(node->slot)==id)
            height=fmax(height,uid_num(d,node->id,"y",0)+uid_num(d,node->id,"height",36));
    }
    return height;
}

int uidSplitPaneIndex(const uid_split_panes *panes, int id) {
    for (int i = 0; i < panes->count; ++i)
        if (panes->items[i].id == id) return i;
    return -1;
}

int uidSplitPanesGet(const uid_document *d, uid_id id, uid_split_panes *out, int *explicit_panes) {
    uid_value value;
    int result = uidGetProperty(d, id, "panes", &value);
    if (result != UID_OK) return result;
    result = uidSplitPanesRead(value.text, out);
    if (result != UID_OK) return result;
    if (explicit_panes) *explicit_panes = out->count > 0;
    if (!out->count) {
        double percent = uid_num(d, id, "firstPanePercent", 50);
        out->count = 2;
        out->items[0] = (uid_split_pane){.id=1,.weight=percent,.minimum=64,.title=uid_dup("窗格 1")};
        out->items[1] = (uid_split_pane){.id=2,.weight=100-percent,.minimum=64,.title=uid_dup("窗格 2")};
        if (!out->items[0].title || !out->items[1].title) {
            uidSplitPanesClear(out);
            return UID_ERROR;
        }
    }
    return UID_OK;
}

const char *uidDockRegionSizeProperty(int region) {
    static const char *const keys[] = {NULL, "leftPercent", "rightPercent", "topPercent", "bottomPercent"};
    return region >= 0 && region < UID_DOCK_REGIONS ? keys[region] : NULL;
}

int uidDockRegionsGet(const uid_document *document, uid_id id, uid_dock_region regions[UID_DOCK_REGIONS]) {
    uid_value value;
    int result=uidGetProperty(document,id,"data.regions",&value);
    return result==UID_OK ? uidDockRegionsRead(value.text,regions) : result;
}

uid_dock_region uidDockEffectiveRegion(const uid_document *document, uid_id id, int region, uid_dock_region rule) {
    if (rule.mode!=UID_DOCK_REGION_DEFAULT || region==UID_DOCK_DOCUMENT) return rule;
    return (uid_dock_region){UID_DOCK_REGION_PORTION,uid_num(document,id,uidDockRegionSizeProperty(region),25)/100};
}

int uidDockTextGet(const uid_document *document, uid_id id, const char *key, uid_dock_text *text) {
    uid_value value;
    int result=uidGetProperty(document,id,key,&value);
    return result==UID_OK ? uidDockTextRead(value.text,text) : result;
}

unsigned uidDockStyleGroups(const uid_document *document, uid_id id) {
    const uid_node_i *node=uid_node(document,id);
    unsigned groups=0;
    for (int i=0; node && i<node->property_count; ++i) {
        const char *key=node->properties[i].id;
        if (!strncmp(key,"metrics.",8)) groups|=UID_DOCK_METRICS_SET;
        if (!strncmp(key,"appearance.",11)) groups|=UID_DOCK_COLORS_SET;
    }
    return groups;
}

double uidDockTabMaxWidth(const uid_document *document, uid_id id) {
    return fmax(uid_num(document,id,"metrics.tabMinWidth",68),uid_num(document,id,"metrics.tabMaxWidth",150));
}

int uid_parent_slot_valid(const uid_document *d, const uid_node_i *parent, const char *slot) {
    if (!parent) return 1;
    int kind=uidSectionKind(parent->type);
    if (kind) {
        uid_sections sections;
        int id=uidSectionSlotId(slot);
        if (!id || uidSectionsGet(d,parent->id,kind,&sections)!=UID_OK) return 0;
        int found=uidSectionIndex(&sections,id)>=0;
        uidSectionsClear(&sections);
        return found;
    }
    if (!strcmp(parent->type,"xui.widget") || !strcmp(parent->type,"xui.scrollFrame") || !strcmp(parent->type,"xui.scrollView") ||
        !strcmp(parent->type,"xui.window") || !strcmp(parent->type,"xui.popup"))
        return !slot || !strcmp(slot,"content");
    if (!strcmp(parent->type, "xui.splitLayout")) {
        int id = uidSplitPaneId(slot);
        uid_split_panes panes;
        if (!id || uidSplitPanesGet(d, parent->id, &panes, NULL) != UID_OK) return 0;
        int found = uidSplitPaneIndex(&panes, id) >= 0;
        uidSplitPanesClear(&panes);
        return found;
    }
    if (strcmp(parent->type, "xui.dockPanel")) return 1;
    int id = uidDockSlotId(slot);
    uid_value value;
    uid_dock_windows windows;
    if (!id || uidGetProperty(d, parent->id, "windows", &value) != UID_OK ||
        uidDockWindowsRead(value.text, &windows) != UID_OK) return 0;
    int found = uidDockWindowIndex(&windows,id)>=0;
    uidDockWindowsClear(&windows);
    return found;
}

int uidAddNode(uid_document *d, const char *type, uid_id parent, const char *slot, uid_id *out) {
    const uid_control_desc *desc, *pd;
    uid_node_i *n, *pn;
    int own, i, r = writable(d), suffix = 1;
    char name[64];
    if (r)
        return r;
    if (!out)
        return UID_INVALID;
    *out = 0;
    desc = uidFindControl(d->context, type);
    if (!desc)
        return UID_NOT_FOUND;
    if (d->count >= UID_MAX_NODES || d->next_node >= INT32_MAX)
        return UID_LIMIT;
    pn = uid_node(d, parent);
    pd = pn ? uidFindControl(d->context, pn->type) : NULL;
    if ((d->count && (!pd || !(pd->flags & UID_CONTAINER))) ||
        (!d->count && (!(desc->flags & UID_ROOT) || parent)) ||
        (d->count && (desc->flags & UID_ROOT)))
        return UID_INVALID;
    if ((slot && !key_ok(slot)) || !uid_parent_slot_valid(d, pn, slot))
        return UID_INVALID;
    do {
        snprintf(name, sizeof(name), "%.48s%d", desc->name_prefix, suffix++);
    } while (uidNodeFindName(d, name));
    own = !d->before;
    if (own && (r = uidBegin(d, "Add control")))
        return r;
    n = realloc(d->nodes, (size_t)(d->count + 1) * sizeof(*n));
    if (!n)
        return finish(d, own, UID_ERROR);
    d->nodes = n;
    n = &n[d->count++];
    memset(n, 0, sizeof(*n));
    n->id = ++d->next_node;
    n->parent = parent;
    snprintf(n->name, sizeof(n->name), "%s", name);
    snprintf(n->type, sizeof(n->type), "%s", type);
    snprintf(n->slot, sizeof(n->slot), "%s", slot ? slot : "content");
    int initial_count=0;
    int button=!strcmp(type,"xui.button");
    int singleInput=uidInputKind(type)==UID_INPUT_SINGLE;
    for (i=0;i<desc->property_count;++i)
        initial_count+=strcmp(desc->properties[i].id,"name") && !uidLayoutIsProperty(desc->properties[i].id) &&
            !legacyTextColorAlias(type,desc->properties[i].id) &&
            !uidCommonIsProperty(desc->properties[i].id) && (!button || !uidButtonIsProperty(desc->properties[i].id)) &&
            (!singleInput || !uidSingleInputIsProperty(desc->properties[i].id));
    n->properties = calloc((size_t)initial_count + 1, sizeof(*n->properties));
    if (!n->properties)
        return finish(d, own, UID_ERROR);
    for (i = 0; i < desc->property_count; ++i) {
        if (!strcmp(desc->properties[i].id,"name") || uidLayoutIsProperty(desc->properties[i].id) ||
            legacyTextColorAlias(type,desc->properties[i].id) ||
            uidCommonIsProperty(desc->properties[i].id) || (button && uidButtonIsProperty(desc->properties[i].id)) ||
            (singleInput && uidSingleInputIsProperty(desc->properties[i].id)))
            continue;
        snprintf(n->properties[n->property_count].id, UID_ID_CAPACITY, "%s",
                 desc->properties[i].id);
        r = uid_value_copy(&n->properties[n->property_count].value, &desc->properties[i].initial);
        if (r)
            return finish(d, own, r);
        ++n->property_count;
    }
    *out = n->id;
    return finish(d, own, UID_OK);
}
int uid_copy_forest(const uid_document *d, const uid_id *roots, int count, char **json) {
    uid_document fragment = {0};
    fragment.nodes = malloc((size_t)d->count * sizeof(*fragment.nodes));
    if (!fragment.nodes)
        return UID_ERROR;
    fragment.nodes[0] = d->nodes[0];
    fragment.nodes[0].property_count = 0;
    fragment.nodes[0].binding_count = 0;
    fragment.count = 1;
    for (int i = 1; i < d->count; ++i) {
        const uid_node_i *node = &d->nodes[i];
        for (const uid_node_i *ancestor = node; ancestor->parent;
             ancestor = uid_node(d, ancestor->parent)) {
            int root = 0;
            while (root < count && roots[root] != ancestor->id)
                ++root;
            if (root == count)
                continue;
            uid_node_i *copy = &fragment.nodes[fragment.count++];
            *copy = *node;
            if (ancestor == node) {
                copy->parent = fragment.nodes[0].id;
                strcpy(copy->slot, "content");
            }
            break;
        }
    }
    int result = uidDocumentSerialize(&fragment, json, NULL);
    free(fragment.nodes);
    return result;
}

int uid_paste_branch(uid_document *d, uid_document *fragment, uid_id source,
                     uid_id parent, const char *slot, int keep_bindings, uid_id *created) {
    uid_node_i *original = uid_node(fragment, source);
    int result = uidAddNode(d, original->type, parent, slot, created);
    if (result)
        return result;
    uid_node_i *copy = uid_node(d, *created);
    /* The parsed fragment owns a separate set of typed values. Transfer those
       values as a unit so coupled properties and legacy keys travel together. */
    uid_prop_i *defaults = copy->properties;
    int default_count = copy->property_count;
    copy->properties = original->properties;
    copy->property_count = original->property_count;
    original->properties = defaults;
    original->property_count = default_count;
    if (keep_bindings) {
        memcpy(copy->bindings, original->bindings, sizeof(copy->bindings));
        copy->binding_count = original->binding_count;
    }
    for (int i = 1; !result && i < fragment->count; ++i) {
        const uid_node_i *child = &fragment->nodes[i];
        if (child->parent == source) {
            uid_id child_id;
            result = uid_paste_branch(d, fragment, child->id, *created, child->slot,
                                      keep_bindings, &child_id);
        }
    }
    return result;
}

int uidReparentNode(uid_document *d, uid_id id, uid_id parent, const char *slot) {
    uid_node_i *n = uid_node(d, id), *p = uid_node(d, parent), *a;
    const uid_control_desc *pd;
    int own, r = writable(d);
    if (r)
        return r;
    pd = p ? uidFindControl(d->context, p->type) : NULL;
    if (!n || !p || !n->parent || !pd || !(pd->flags & UID_CONTAINER) || !key_ok(slot) ||
        !uid_parent_slot_valid(d, p, slot))
        return UID_INVALID;
    for (a = p; a; a = uid_node(d, a->parent))
        if (a == n)
            return UID_INVALID;
    own = !d->before;
    if (own && (r = uidBegin(d, "Move into container")))
        return r;
    n->parent = parent;
    snprintf(n->slot, sizeof(n->slot), "%s", slot);
    return finish(d, own, UID_OK);
}
int uid_reorder_child(uid_document *d, uid_id child, uid_id sibling, int after)
{
    int result=writable(d);
    if (result) return result;
    const uid_node_i *node=uid_node(d,child), *target=uid_node(d,sibling);
    if (!node || !target || !node->parent || node->parent!=target->parent || strcmp(node->slot,target->slot))
        return UID_INVALID;
    if (node==target) return UID_OK;
    int indices[UID_MAX_NODES], count=0, source=-1, destination=-1;
    for (int i=0;i<d->count;++i) {
        if (d->nodes[i].parent!=node->parent || strcmp(d->nodes[i].slot,node->slot)) continue;
        if (d->nodes[i].id==child) source=count;
        if (d->nodes[i].id==sibling) destination=count;
        indices[count++]=i;
    }
    destination+=(after!=0)-(source<destination);
    if (source==destination) return UID_OK;
    int own=!d->before;
    if (own && (result=uidBegin(d,"Arrange control"))) return result;
    uid_node_i moving=d->nodes[indices[source]];
    int step=source<destination ? 1 : -1;
    for (int i=source;i!=destination;i+=step)
        d->nodes[indices[i]]=d->nodes[indices[i+step]];
    d->nodes[indices[destination]]=moving;
    return finish(d,own,UID_OK);
}
static int descendant(const uid_document *d, uid_id id, uid_id parent) {
    uid_node_i *n;
    int limit = 0;
    for (n = uid_node(d, id); n && limit++ < UID_MAX_NODES; n = uid_node(d, n->parent))
        if (n->id == parent)
            return 1;
    return 0;
}
int uidDeleteNode(uid_document *d, uid_id id) {
    int i, own, r = writable(d);
    unsigned char remove[UID_MAX_NODES] = {0};
    if (r)
        return r;
    if (!uid_node(d, id) || id == uidDocumentRoot(d))
        return UID_INVALID;
    own = !d->before;
    if (own && (r = uidBegin(d, "Delete control")))
        return r;
    for (i = 0; i < d->count; ++i)
        remove[i] = (unsigned char)descendant(d, d->nodes[i].id, id);
    for (i = d->count - 1; i >= 0; --i)
        if (remove[i]) {
            node_clear(&d->nodes[i]);
            memmove(&d->nodes[i], &d->nodes[i + 1], (size_t)(--d->count - i) * sizeof(*d->nodes));
        }
    return finish(d, own, UID_OK);
}
int uidSetBinding(uid_document *d, uid_id id, const char *event, const char *handler) {
    uid_node_i *n = uid_node(d, id);
    int i, own, r = writable(d);
    if (r)
        return r;
    if (!n || !uidFindEvent(d->context, n->type, event) || !handler ||
        (*handler && !uidIdentifierValid(handler)))
        return UID_INVALID;
    own = !d->before;
    if (own && (r = uidBegin(d, "Bind event")))
        return r;
    for (i = 0; i < n->binding_count; ++i)
        if (!strcmp(n->bindings[i].event_id, event))
            break;
    if (!*handler) {
        if (i < n->binding_count)
            memmove(&n->bindings[i], &n->bindings[i + 1],
                    (size_t)(--n->binding_count - i) * sizeof(n->bindings[0]));
    } else {
        if (i == n->binding_count) {
            if (i == UID_MAX_EVENTS)
                return finish(d, own, UID_LIMIT);
            ++n->binding_count;
        }
        snprintf(n->bindings[i].event_id, UID_ID_CAPACITY, "%s", event);
        snprintf(n->bindings[i].handler, UID_ID_CAPACITY, "%s", handler);
    }
    return finish(d, own, UID_OK);
}
int uidCanUndo(const uid_document *d) {
    return d && !d->before && d->undo_count > 0;
}
int uidCanRedo(const uid_document *d) {
    return d && !d->before && d->redo_count > 0;
}
static int travel(uid_document *d, int redo) {
    uid_history_i h;
    int r = writable(d);
    if (r)
        return r;
    if (d->before)
        return UID_BUSY;
    if (redo ? !d->redo_count : !d->undo_count)
        return UID_NOT_FOUND;
    h = redo ? d->redo[d->redo_count - 1] : d->undo[d->undo_count - 1];
    size_t remove_size = redo ? h.before_size : h.after_size;
    size_t insert_size = redo ? h.after_size : h.before_size;
    const char *removed = redo ? h.replaced : h.replaced + h.before_size;
    const char *inserted = redo ? h.replaced + h.before_size : h.replaced;
    if (!d->history_text || h.offset > d->history_size || remove_size > d->history_size - h.offset ||
        memcmp(d->history_text + h.offset, removed, remove_size))
        return uid_fail(d->context, UID_CONFLICT, "History entry does not match its document checkpoint");
    size_t suffix = d->history_size - h.offset - remove_size;
    size_t size = h.offset + insert_size + suffix;
    char *checkpoint = malloc(size + 1);
    if (!checkpoint)
        return UID_ERROR;
    memcpy(checkpoint, d->history_text, h.offset);
    memcpy(checkpoint + h.offset, inserted, insert_size);
    memcpy(checkpoint + h.offset + insert_size, d->history_text + h.offset + remove_size, suffix);
    checkpoint[size] = 0;
    r = uid_parse(d, checkpoint, size);
    if (r) {
        free(checkpoint);
        return r;
    }
    free(d->history_text);
    d->history_text = checkpoint;
    d->history_size = size;
    if (redo) {
        --d->redo_count;
        history_push(d->undo, &d->undo_count, h);
    } else {
        --d->undo_count;
        history_push(d->redo, &d->redo_count, h);
    }
    ++d->revision;
    uid_notify(d, redo ? "Redo" : "Undo");
    return UID_OK;
}
int uidUndo(uid_document *d) {
    return travel(d, 0);
}
int uidRedo(uid_document *d) {
    return travel(d, 1);
}
int uidDocumentMatchesSaved(const uid_document *d, const char *json) {
    return d && d->clean && json && strcmp(d->clean, json) == 0;
}
int uidDocumentDirty(const uid_document *d) {
    char *s = NULL;
    int dirty;
    if (!d)
        return 0;
    if (!d->clean)
        return 1;
    if (uidDocumentSerialize(d, &s, NULL))
        return 1;
    dirty = !uidDocumentMatchesSaved(d, s);
    free(s);
    return dirty;
}
int uidDocumentCreate(uid_context *c, const char *name, uid_document **out) {
    uid_document *d;
    uid_id id;
    int r;
    if (!c || !out || !uidIdentifierValid(name))
        return UID_INVALID;
    *out = NULL;
    if (c->callbacks)
        return UID_BUSY;
    d = calloc(1, sizeof(*d));
    if (!d)
        return UID_ERROR;
    d->context = c;
    d->id = ++c->next_doc;
    d->revision = 1;
    d->constructing = 1;
    ++c->documents;
    r = uidAddNode(d, "xui.form", 0, "content", &id);
    if (!r)
        r = uidRenameNode(d, id, name);
    if (r) {
        document_release(d);
        return r;
    }
    history_clear(d->undo, &d->undo_count);
    free(d->history_text);
    d->history_text = NULL;
    d->history_size = 0;
    r = uidDocumentSerialize(d, &d->clean, NULL);
    if (r) {
        document_release(d);
        return r;
    }
    d->constructing = 0;
    *out = d;
    return UID_OK;
}
int uidDocumentLoad(uid_context *c, const char *json, size_t size, uid_document **out) {
    uid_document *d;
    int r;
    if (!c || !out || !json)
        return UID_INVALID;
    *out = NULL;
    if (c->callbacks)
        return UID_BUSY;
    d = calloc(1, sizeof(*d));
    if (!d)
        return UID_ERROR;
    d->context = c;
    d->id = ++c->next_doc;
    d->revision = 1;
    r = uid_parse(d, json, size);
    if (!r && !d->count)
        r = UID_INVALID;
    if (r) {
        uid_clear_nodes(d);
        free(d);
        return r;
    }
    ++c->documents;
    r = uidDocumentSerialize(d, &d->clean, NULL);
    if (r) {
        document_release(d);
        return r;
    }
    *out = d;
    return UID_OK;
}
int uidSnapshotCreate(const uid_document *d, uid_snapshot **out) {
    uid_snapshot *s;
    int r;
    if (!d || !out || d->before)
        return UID_BUSY;
    *out = NULL;
    s = calloc(1, sizeof(*s));
    if (!s)
        return UID_ERROR;
    s->data.context = d->context;
    s->data.snapshot = 1;
    s->source_id = d->id;
    s->revision = d->revision;
    s->data.id = d->id;
    s->data.revision = d->revision;
    r = uidDocumentSerialize(d, &s->json, NULL);
    if (!r)
        r = uid_parse(&s->data, s->json, strlen(s->json));
    if (r) {
        uid_clear_nodes(&s->data);
        free(s->json);
        free(s);
        return r;
    }
    ++d->context->snapshots;
    *out = s;
    return UID_OK;
}
void uidSnapshotDestroy(uid_snapshot *s) {
    if (s) {
        uid_clear_nodes(&s->data);
        --s->data.context->snapshots;
        free(s->json);
        free(s);
    }
}
const uid_document *uidSnapshotDocument(const uid_snapshot *s) {
    return s ? &s->data : NULL;
}
uint64_t uidSnapshotRevision(const uid_snapshot *s) {
    return s ? s->revision : 0;
}
int uidDocumentMarkSaved(uid_document *d, const uid_snapshot *s) {
    char *copy;
    int r = writable(d);
    if (r)
        return r;
    if (!s || s->source_id != d->id || s->data.context != d->context)
        return UID_INVALID;
    copy = uid_dup(s->json);
    if (!copy)
        return UID_ERROR;
    free(d->clean);
    d->clean = copy;
    uid_notify(d, "Saved");
    return UID_OK;
}
int uidAcceptResult(const uid_document *d, uint64_t id, uint64_t rev) {
    return d && d->id == id && d->revision == rev;
}

unsigned uidListStyleGroups(const uid_document *document, uid_id id) {
    const uid_node_i *node=uid_node(document,id);
    unsigned groups=0;
    for (int i=0; node && i<node->property_count; ++i) {
        const char *key=node->properties[i].id;
#define METRIC(KEY,...) if (!strcmp(key,KEY)) groups|=UID_LIST_SIZE;
#define PALETTE(KEY,...) if (!strcmp(key,KEY)) groups|=UID_LIST_PALETTE;
#define SCROLL(KEY,...) if (!strcmp(key,KEY)) groups|=UID_LIST_SCROLL_PALETTE;
        UID_LIST_METRICS(METRIC)
        UID_LIST_COLORS(PALETTE)
        UID_LIST_SCROLL_COLORS(SCROLL)
#undef SCROLL
#undef PALETTE
#undef METRIC
    }
    return groups;
}

static int list_items_valid(const uid_document *d, uid_id id, const uid_value *value, void *user) {
    (void)d;
    (void)id;
    (void)user;
    uid_list_rows rows;
    int result = uidListRowsRead(value->text, &rows);
    uidListRowsClear(&rows);
    return result;
}

static int table_columns_valid(const uid_document *d, uid_id id, const uid_value *value, void *user) {
    (void)d;
    (void)id;
    (void)user;
    uid_table_columns columns;
    int result = uidTableColumnsRead(value->text, &columns);
    uidTableColumnsClear(&columns);
    return result;
}

int uidTableHasStyle(const uid_document *document, uid_id id, int grid) {
    if (!grid) return 1;
    const uid_node_i *node = uid_node(document,id);
    if (!node) return 0;
    /* Layout, selection, scrolling and edit mode do not author the table's palette. */
    for (int i = 0; i < node->property_count; ++i) {
        const char *key = node->properties[i].id;
        if (!strncmp(key,"appearance.",11) || !strncmp(key,"metrics.",8) ||
            !strcmp(key,"behavior.scrollbarMode")) return 1;
    }
    return 0;
}

static int integer_valid(const uid_document *document, uid_id id, const uid_value *value, void *user) {
    (void)document;
    (void)id;
    (void)user;
    return floor(value->number) == value->number ? UID_OK : UID_INVALID;
}

static int table_styles_valid(const uid_document *document, uid_id id, const uid_value *value, void *user) {
    (void)document;
    (void)id;
    uid_table_styles styles;
    int result = uidTableStylesRead(value->text,user != NULL,&styles);
    uidTableStylesClear(&styles);
    return result;
}

static int table_editors_valid(const uid_document *document, uid_id id, const uid_value *value, void *user) {
    (void)document;
    (void)id;
    (void)user;
    if (!strcmp(value->text,"[]")) return UID_OK;
    uid_table_editor_rules *rules=malloc(sizeof(*rules));
    if (!rules) return UID_ERROR;
    int result=uidTableEditorRulesRead(value->text,rules);
    uidTableEditorRulesClear(rules);
    free(rules);
    return result;
}

static int split_panes_valid(const uid_document *d, uid_id id, const uid_value *value, void *user) {
    (void)user;
    uid_split_panes panes;
    int result = uidSplitPanesRead(value->text, &panes);
    if (result != UID_OK) return result;
    for (int i = 0; i < d->count && result == UID_OK; ++i) {
        const uid_node_i *child = &d->nodes[i];
        if (child->parent != id) continue;
        int slot = uidSplitPaneId(child->slot);
        if (panes.count ? uidSplitPaneIndex(&panes, slot) < 0 : slot != 1 && slot != 2)
            result = uid_fail(d->context, UID_CONFLICT, "Move the controls out of the pane before removing it");
    }
    uidSplitPanesClear(&panes);
    return result;
}

static int table_rows_valid(const uid_document *d, uid_id id, const uid_value *value, void *user) {
    (void)d;
    (void)id;
    (void)user;
    uid_table_rows rows;
    int result = uidTableRowsRead(value->text, &rows);
    uidTableRowsClear(&rows);
    return result;
}

static int table_merges_valid(const uid_document *d, uid_id id, const uid_value *value, void *user) {
    (void)d;
    (void)id;
    (void)user;
    uid_table_merges merges;
    return uidTableMergesRead(value->text,&merges);
}

static int tree_items_valid(const uid_document *d, uid_id id, const uid_value *value, void *user) {
    (void)d;
    (void)id;
    (void)user;
    uid_tree_items items;
    int result = uidTreeItemsRead(value->text,&items);
    uidTreeItemsClear(&items);
    return result;
}

static int radio_options_valid(const uid_document *document,uid_id id,const uid_value *value,void *user)
{
    (void)document;
    (void)id;
    (void)user;
    uid_list_rows options;
    int result=uidListRowsRead(value->text,&options);
    if (!result && options.count>UID_RADIO_OPTIONS_LIMIT) result=UID_LIMIT;
    uidListRowsClear(&options);
    return result;
}

static int combo_items_valid(const uid_document *document,uid_id id,const uid_value *value,void *user)
{
    (void)document;
    (void)id;
    (void)user;
    uid_combo_items items;
    int result=uidComboItemsRead(value->text,&items);
    uidComboItemsClear(&items);
    return result;
}

static int grid_rows_valid(const uid_document *doc,uid_id id,const uid_value *value,void *user)
{
    (void)doc;
    (void)id;
    (void)user;
    uid_grid_data *data;
    int result=uidGridDataRead(value->text,&data);
    uidGridDataDestroy(data);
    return result;
}

static int terminal_rows_valid(const uid_document *document,uid_id id,const uid_value *value,void *user)
{
    (void)document;
    (void)id;
    uid_terminal_edit data={0};
    return uidTerminalRead(value->text,(int)(intptr_t)user,&data);
}

static int timeline_rows_valid(const uid_document *document,uid_id id,const uid_value *value,void *user)
{
    (void)document;
    (void)id;
    uid_timeline_rows rows;
    int result=uidTimelineRead(value->text,(int)(intptr_t)user,&rows);
    uidTimelineRowsClear(&rows);
    return result;
}

static int message_rows_valid(const uid_document *document,uid_id id,const uid_value *value,void *user)
{
    (void)document;
    (void)id;
    (void)user;
    uid_messages rows;
    int result=uidMessagesRead(value->text,&rows);
    uidMessagesClear(&rows);
    return result;
}

static int cascader_items_valid(const uid_document *document,uid_id id,const uid_value *value,void *user)
{
    (void)document;
    (void)id;
    (void)user;
    uid_tree_items tree;
    int result=uidCascaderItemsRead(value->text,&tree);
    uidTreeItemsClear(&tree);
    return result;
}

static int color_palette_valid(const uid_document *document, uid_id id, const uid_value *value, void *user)
{
    (void)document;
    (void)id;
    (void)user;
    uid_color_palette palette;
    return uidColorPaletteRead(value->text,&palette);
}

static int picker_hex_valid(const uid_document *document, uid_id id, const uid_value *value, void *user)
{
    (void)document;
    (void)id;
    (void)user;
    uint32_t color;
    return uidColorPickerHex(value->text,&color) ? UID_OK : UID_INVALID;
}

static int breadcrumb_valid(const uid_document *document, uid_id id, const uid_value *value, void *user)
{
    (void)document;
    (void)id;
    (void)user;
    uid_breadcrumb_items items;
    int result=uidBreadcrumbItemsRead(value->text,&items);
    uidBreadcrumbItemsClear(&items);
    return result;
}

static int sections_valid(const uid_document *d, uid_id id, const uid_value *value, void *user) {
    uid_sections sections;
    int kind=(int)(intptr_t)user;
    int result=uidSectionsRead(value->text,kind,&sections);
    if (!result && kind==UID_SECTION_CAROUSEL && sections.count<1) result=UID_INVALID;
    for (int i=0; result==UID_OK && i<d->count; ++i) {
        const uid_node_i *child=&d->nodes[i];
        if (child->parent==id && uidSectionIndex(&sections,uidSectionSlotId(child->slot))<0)
            result=uid_fail(d->context,UID_CONFLICT,"Move child controls before removing their page or section.");
    }
    uidSectionsClear(&sections);
    return result;
}

static int dock_windows_valid(const uid_document *d, uid_id id, const uid_value *value, void *user) {
    (void)user;
    uid_dock_windows windows;
    int result = uidDockWindowsRead(value->text, &windows);
    for (int i = 0; result == UID_OK && i < d->count; ++i) {
        const uid_node_i *child = &d->nodes[i];
        if (child->parent != id) continue;
        int slot = uidDockSlotId(child->slot);
        if (uidDockWindowIndex(&windows,slot)<0)
            result = uid_fail(d->context, UID_CONFLICT, "Move the child controls before deleting their dock window.");
    }
    uidDockWindowsClear(&windows);
    return result;
}

static int dock_regions_valid(const uid_document *d, uid_id id, const uid_value *value, void *user) {
    (void)d; (void)id; (void)user;
    uid_dock_region regions[UID_DOCK_REGIONS];
    return uidDockRegionsRead(value->text,regions);
}

static int dock_text_valid(const uid_document *d, uid_id id, const uid_value *value, void *user) {
    (void)d; (void)id; (void)user;
    uid_dock_text text;
    return uidDockTextRead(value->text,&text);
}

int uid_choice_valid(const uid_property_desc *schema, double value) {
    if (!schema->choice_count) return 1;
    for (int i = 0; i < schema->choice_count; ++i)
        if (schema->choices[i].value == value) return 1;
    return 0;
}

static int validate_interval(const uid_document *d, uid_id id, const uid_value *value, void *user) {
    int editing_minimum = user != NULL;
    double minimum = editing_minimum ? value->number : uid_num(d, id, "value.minInterval", 0);
    double maximum = editing_minimum ? uid_num(d, id, "value.maxInterval", 0) : value->number;
    return maximum == 0 || (float)minimum <= (float)maximum ? UID_OK :
        uid_fail(d->context, UID_INVALID, "Minimum interval must not exceed the maximum interval");
}

static int validate_step_rows(const uid_document *d, uid_id id, const uid_value *value, void *user) {
    (void)id;
    (void)user;
    uid_list_rows rows;
    int result=uidListRowsRead(value->text,&rows);
    if (result==UID_OK && rows.count>UID_STEP_MAX_STEPS)
        result=uid_fail(d->context,UID_LIMIT,"步骤条最多支持 16 步。");
    uidListRowsClear(&rows);
    return result;
}

static int validate_qr_content(const uid_document *d, const char *text, int maximum) {
    size_t capacity=uidQrByteCapacity(maximum);
    return text && capacity && strlen(text)<=capacity ? UID_OK :
        uid_fail(d->context,UID_INVALID,"二维码内容超过当前最大版本的容量。请缩短内容或提高最大版本。");
}

int uidQrSetEncoding(uid_document *d, uid_id id, const char *text, int minimum, int maximum) {
    const uid_node_i *node=uid_node(d,id);
    if (!node || strcmp(node->type,"xui.qrCode")) return UID_NOT_FOUND;
    if (minimum<1 || maximum>10 || minimum>maximum)
        return uid_fail(d->context,UID_INVALID,"请检查二维码版本范围。");
    int result=validate_qr_content(d,text,maximum);
    if (result) return result;
    int oldMinimum=(int)uid_num(d,id,"behavior.minVersion",1);
    int oldMaximum=(int)uid_num(d,id,"behavior.maxVersion",10);
    int textChanged=strcmp(text,uid_text(d,id,"data.value",UID_QR_DEFAULT_VALUE))!=0;
    if (!textChanged && minimum==oldMinimum && maximum==oldMaximum) return UID_OK;
    result=uidBegin(d,"Edit QR encoding");
    if (result) return result;
    /* Expand first or shrink last so the per-property validators always see a valid encoding. */
    if (maximum>oldMaximum) result=uidSetProperty(d,id,"behavior.maxVersion",uidNumber(maximum));
    if (!result && textChanged) result=uidSetProperty(d,id,"data.value",uidString(text));
    if (!result && minimum!=oldMinimum) result=uidSetProperty(d,id,"behavior.minVersion",uidNumber(minimum));
    if (!result && maximum<oldMaximum) result=uidSetProperty(d,id,"behavior.maxVersion",uidNumber(maximum));
    return finish(d,1,result);
}

static int validate_qr_value(const uid_document *d, uid_id id, const uid_value *value, void *user) {
    (void)user;
    return validate_qr_content(d,value->text,(int)uid_num(d,id,"behavior.maxVersion",10));
}

static int validate_qr_minimum(const uid_document *d, uid_id id, const uid_value *value, void *user) {
    (void)user;
    return value->number==floor(value->number) && value->number<=uid_num(d,id,"behavior.maxVersion",10) ? UID_OK :
        uid_fail(d->context,UID_INVALID,"最小版本必须为整数，且不能大于最大版本。");
}

static int validate_qr_maximum(const uid_document *d, uid_id id, const uid_value *value, void *user) {
    (void)user;
    if (value->number!=floor(value->number) || value->number<uid_num(d,id,"behavior.minVersion",1))
        return uid_fail(d->context,UID_INVALID,"最大版本必须为整数，且不能小于最小版本。");
    return validate_qr_content(d,uid_text(d,id,"data.value",UID_QR_DEFAULT_VALUE),(int)value->number);
}

static int validate_canvas_commands(const uid_document *d, uid_id id, const uid_value *value, void *user) {
    (void)d;
    (void)id;
    (void)user;
    uid_canvas_commands commands;
    int result=uidCanvasCommandsRead(value->text,&commands);
    uidCanvasCommandsClear(&commands);
    return result;
}

static int validate_chart_data(const uid_document *d, uid_id id, const uid_value *value, void *user) {
    (void)d;
    (void)id;
    uid_chart_data data={0};
    int result=user ? uidChartPointsRead(value->text,&data) : uidChartSeriesRead(value->text,&data);
    uidChartDataClear(&data);
    return result;
}

static int validate_code_rows(const uid_document *d, uid_id id, const uid_value *value, void *user) {
    (void)id;
    int part=(int)(intptr_t)user;
    uid_code_rows rows;
    int result=uidCodeRowsRead(value->text,part,&rows);
    uidCodeRowsClear(&rows,part);
    return result ? uid_fail(d->context,result,"CodeEdit rows do not match the property schema") : UID_OK;
}

static int validate_graph_rows(const uid_document *d, uid_id id, const uid_value *value, void *user) {
    (void)id;
    (void)user;
    xvalue *rows=NULL;
    int result=uidGraphRowsRead(value->text,&rows);
    xrtValueRelease(rows);
    return result ? uid_fail(d->context,result,"Graph rows must be objects") : UID_OK;
}

static int validate_chart_lod(const uid_document *d, uid_id id, const uid_value *value, void *user) {
    (void)id;
    (void)user;
    return floor(value->number)==value->number ? UID_OK : uid_fail(d->context,UID_INVALID,"简化绘制阈值必须为整数。");
}

static int validate_bar_items(const uid_document *d, uid_id id, const uid_value *value, void *user) {
    (void)d;
    (void)id;
    uid_bar_items items;
    int result=uidBarItemsRead(value->text,(int)(intptr_t)user,&items);
    uidBarItemsClear(&items);
    return result;
}

static int validate_bar_hover(const uid_document *d, uid_id id, const uid_value *value, void *user) {
    (void)id;
    (void)user;
    return floor(value->number)==value->number ? UID_OK : uid_fail(d->context,UID_INVALID,"条目索引必须为整数。");
}

static int validate_menu_part(const uid_document *d, uid_id id, const uid_value *value, void *user) {
    (void)d;
    (void)id;
    uid_menu_data data={0};
    int result=uidMenuPartRead(value->text,(int)(intptr_t)user,&data);
    uidMenuDataClear(&data);
    return result;
}

static int validate_popup_labels(const uid_document *d, uid_id id, const uid_value *value, void *user) {
    (void)d;
    (void)id;
    (void)user;
    uid_popup_labels labels;
    int result=uidPopupLabelsRead(value->text,&labels);
    uidPopupLabelsClear(&labels);
    return result;
}

static int validate_tag_items(const uid_document *d,uid_id id,const uid_value *value,void *user) {
    (void)d;
    (void)id;
    (void)user;
    uid_tag_items items={0};
    int result=uidTagItemsRead(value->text,&items);
    uidTagItemsClear(&items);
    return result;
}

static int validate_input_titles(const uid_document *d,uid_id id,const uid_value *value,void *user) {
    (void)d;
    (void)id;
    (void)user;
    uid_input_titles titles={0};
    int result=uidInputTitlesRead(value->text,&titles);
    uidInputTitlesClear(&titles);
    return result;
}

static int validate_file_dialog_rows(const uid_document *d,uid_id id,const uid_value *value,void *user) {
    (void)d;
    (void)id;
    if (value->kind!=UID_ARRAY) return UID_INVALID;
    uid_file_rows rows;
    int result=uidFileRowsRead(&rows,(int)(intptr_t)user,value->text);
    uidFileRowsClear(&rows);
    return result;
}

static int validate_msgbox_buttons(const uid_document *d,uid_id id,const uid_value *value,void *user) {
    (void)d;
    (void)id;
    if (value->kind!=UID_ARRAY) return UID_INVALID;
    uid_msgbox_buttons buttons={0};
    int result=uidMsgBoxPartRead(&buttons,user!=NULL,value->text);
    uidMsgBoxButtonsClear(&buttons);
    return result;
}

static int validate_toast_queue(const uid_document *d, uid_id id, const uid_value *value, void *user) {
    (void)d;
    (void)id;
    (void)user;
    uid_toast_queue queue;
    int result=uidToastQueueRead(value->text,&queue);
    uidToastQueueClear(&queue);
    return result;
}

static const char *const chart_range_keys[2][5]={
    {"viewport.minX","viewport.maxX","viewport.minY","viewport.maxY","viewport.useViewRange"},
    {"viewport.brushMinX","viewport.brushMaxX","viewport.brushMinY","viewport.brushMaxY","viewport.useBrushRange"},
};

static int validate_chart_range(const uid_document *d, uid_id id, const uid_value *value, void *user) {
    const char *property=user;
    const char *const *keys=chart_range_keys[0];
    int enabled=!strcmp(property,keys[4]) ? value->number!=0 : uid_num(d,id,keys[4],0)!=0;
    if (!enabled) return UID_OK;
    double bounds[4];
    for (int i=0;i<4;++i)
        bounds[i]=!strcmp(property,keys[i]) ? value->number : uid_num(d,id,keys[i],i%2 ? 10 : 0);
    return uidChartRangeValid(0,bounds) ? UID_OK : uid_fail(d->context,UID_INVALID,"两条轴的最小值都必须小于最大值。");
}

int uidChartSetViewport(uid_document *d, uid_id id, int brush, int enabled, const double bounds[4]) {
    const char *const *keys=chart_range_keys[brush!=0];
    uid_value initial[5];
    int coordinatesChanged=0;
    enabled=enabled!=0;
    if (!bounds) return UID_INVALID;
    for (int i=0;i<5;++i) {
        int result=uidGetProperty(d,id,keys[i],&initial[i]);
        if (result) return result;
        if (i<4) coordinatesChanged|=initial[i].number!=bounds[i];
    }
    int active=initial[4].number!=0;
    if (!coordinatesChanged && enabled==active) return UID_OK;
    if (enabled && !uidChartRangeValid(brush,bounds))
        return uid_fail(d->context,UID_INVALID,brush ? "选区在两条轴上都必须有宽度。" : "两条轴的最小值都必须小于最大值。");
    int result=uidBegin(d,brush ? "Edit chart brush" : "Edit chart viewport");
    if (result) return result;
    // Both endpoints change together. Validate the active range after all coordinates are in place.
    if (active && (!enabled || (!brush && coordinatesChanged))) {
        result=uidSetProperty(d,id,keys[4],uidBool(0));
        active=0;
    }
    for (int i=0;i<4 && !result;++i) {
        if (bounds[i]==initial[i].number) continue;
        result=uidSetProperty(d,id,keys[i],uidNumber(bounds[i]));
    }
    if (!result && enabled!=active)
        result=uidSetProperty(d,id,keys[4],uidBool(enabled));
    return finish(d,1,result);
}

static int register_builtin_control(uid_context *c,const uid_control_desc *control) {
    uid_property_desc properties[UID_MAX_PROPERTIES];
    int layout_count;
    const uid_property_desc *layout=uidLayoutProperties(&layout_count);
    int common_count;
    const uid_property_desc *common=uidCommonProperties(&common_count);
    int font=uidCommonFontSupported(control->id);
    int toast=!strcmp(control->id,"xui.toast");
    int count=control->property_count;
    if (count+layout_count>UID_MAX_PROPERTIES) return UID_LIMIT;
    memcpy(properties,control->properties,(size_t)count*sizeof(*properties));
    memcpy(properties+count,layout,(size_t)layout_count*sizeof(*properties));
    count+=layout_count;
    for (int i=0;i<common_count;++i) {
        if (!font && uidCommonIsFont(common[i].id)) continue;
        if (count>=UID_MAX_PROPERTIES) return UID_LIMIT;
        uid_property_desc property=common[i];
        if (toast) {
            if (!strcmp(property.id,"cache.policy")) property.initial.number=XUI_CACHE_POLICY_SELF;
            else if (!strcmp(property.id,"cache.updateAllStates") || !strcmp(property.id,"cache.clearOnUpdate"))
                property.initial.number=1;
        }
        properties[count++]=property;
    }
    int specialized_count=0;
    const uid_property_desc *specialized=NULL;
    if (!strcmp(control->id,"xui.button")) specialized=uidButtonProperties(&specialized_count);
    else if (uidInputKind(control->id)==UID_INPUT_SINGLE) specialized=uidSingleInputProperties(&specialized_count);
    else if (uidSelectionKind(control->id)==UID_SELECTION_CHECKBOX) specialized=uidCheckboxProperties(&specialized_count);
    else if (!strcmp(control->id,"xui.panel")) specialized=uidPanelProperties(&specialized_count);
    else if (!strcmp(control->id,"xui.label")) specialized=uidLabelProperties(&specialized_count);
    if (specialized_count) {
        if (count+specialized_count>UID_MAX_PROPERTIES) return UID_LIMIT;
        memcpy(properties+count,specialized,(size_t)specialized_count*sizeof(*properties));
        count+=specialized_count;
    }
    uid_control_desc merged=*control;
    merged.properties=properties;
    merged.property_count=count;
    return uidRegisterControl(c,&merged);
}

static int register_scalar_controls(uid_context *c) {
    static const uid_choice orientationChoices[] = {{"水平", 0}, {"垂直", 1}};
    static const uid_choice alignChoices[] = {{"起始", 0}, {"居中", 1}, {"末尾", 2}, {"拉伸", 3}};
    static const uid_choice lineStyleChoices[] = {{"实线", 0}, {"点线", 1}, {"虚线", 2}, {"点划线", 3}};
    static const uid_choice scrollModeChoices[] = {{"完整", 0}, {"紧凑", 1}};
    static const uid_choice popupAnchors[]={{"左下角",0},{"右下角",1},{"左上角",2},{"右上角",3},{"光标",4},{"固定点",5}};
    static const uid_choice popupDirections[]={{"右下",0},{"右上",1},{"左下",2},{"左上",3}};
    static const uid_choice popupOutside[]={{"关闭",0},{"继续传递点击",1},{"拦截点击",2}};
    static const uid_choice popupOwner[]={{"继续传递点击",0},{"关闭",1},{"切换",2},{"拦截点击",3}};
    static const uid_choice popupEscape[]={{"关闭",0},{"忽略",1}};
    static const uid_choice popupFocus[]={{"弹出面板",0},{"保留焦点",1},{"第一个可聚焦控件",2},{"由代码指定",3}};
    static const uid_choice tipTypes[]={{"无",-1},{"信息",0},{"疑问",1},{"警告",2},{"错误",3}};
    static const uid_choice findModes[]={{"关闭",0},{"下一处",1},{"上一处",2},{"全部匹配",3}};
    static const uid_choice findWindows[]={{"无",0},{"查找",1},{"替换",2}};
    static const uid_choice fileModes[]={{"打开文件",1},{"保存文件",2},{"选择文件夹",3}};
    static const uid_choice msgboxModes[]={{"确定",0},{"确定 / 取消",1},{"是 / 否",2},{"是 / 否 / 取消",3},{"自定义",4}};
    static const uid_choice toastTypes[]={{"信息",0},{"成功",1},{"警告",2},{"错误",3}};
    static const uid_choice toastPositions[]={{"右上",0},{"左上",1},{"右下",2},{"左下",3},{"顶部居中",4},{"底部居中",5}};
    static const uid_choice toastDirections[]={{"自动",0},{"向下",1},{"向上",2}};
    static const uid_choice scrollButtonChoices[] = {{"自动", 0}, {"显示", 1}, {"隐藏", 2}};
    static const uid_choice scrollPolicyChoices[] = {{"自动", 0}, {"始终显示", 1}, {"隐藏", 2}};
    static const uid_choice wheelAxisChoices[] = {{"垂直", 0}, {"水平", 1}, {"双向", 2}};
    static const uid_choice cornerModeChoices[] = {{"无", 0}, {"自动", 1}, {"尺寸手柄", 2}};
    static const uid_choice textAlignment[]={{"左对齐",272},{"居中",273},{"右对齐",274}};
    static const uid_choice imageModes[]={{"原始大小",0},{"拉伸",1},{"适应",2},{"裁切填满",3},{"仅缩小",4},{"自定义区域",5}};
    static const uid_choice imageAlign[]={{"起点",0},{"居中",1},{"末端",2},{"拉伸",3}};
    static const uid_choice chartTypes[]={{"折线",1},{"柱形",2},{"饼图",3},{"散点",4}};
    static const uid_choice chartAxes[]={{"数值",1},{"分类",2}};
    static const uid_choice chartBars[]={{"并排",0},{"堆叠",1}};
    static const uid_choice chartDirections[]={{"垂直",0},{"水平",1}};
    static const uid_choice chartPies[]={{"饼图",0},{"玫瑰图",1}};
    static const uid_choice progressDirections[]={{"从左向右",0},{"从右向左",1},{"从下向上",2},{"从上向下",3}};
    static const uid_choice progressFillModes[]={{"随长度缩放",0},{"逐渐显露",1}};
    static const uid_choice patchModes[]={{"拉伸",0},{"平铺",1}};
    static const uid_choice stepStyles[]={{"箭头",0},{"圆点",1},{"垂直",2}};
    static const uid_event_desc change = {"valueChanged", "数值变化", "双击创建或定位事件函数。", UID_NUMBER,{0}};
    static const uid_event_desc range_change = {"valueChanged", "范围变化", "传入范围的起始值和结束值。", UID_NUMBER,{UID_NUMBER}};
    static const uid_event_desc offset_change = {"offsetChanged", "滚动位置变化", "传入水平和垂直偏移。", UID_NUMBER,{UID_NUMBER}};
#define SCALAR_COUNT(A) (int)(sizeof(A) / sizeof(*(A)))
#define SCALAR_NUMBER(FIELD, ID, NAME, GROUP, DEFAULT, MIN, MAX) \
    {.id=ID,.name=NAME,.category=GROUP,.description=NAME,.initial={UID_NUMBER,DEFAULT,NULL}, \
     .flags=UID_MULTIEDIT,.minimum=MIN,.maximum=MAX},
#define SCALAR_COLOR(FIELD, ID, NAME, DEFAULT) \
    {.id=ID,.name=NAME,.category="外观",.description=NAME,.initial={UID_COLOR,DEFAULT,NULL}, \
     .flags=UID_MULTIEDIT,.minimum=0,.maximum=4294967295.0},
#define SCALAR_CHOICE(FIELD, ID, NAME, DEFAULT, CHOICES) \
    {.id=ID,.name=NAME,.category="行为",.description=NAME,.initial={UID_NUMBER,DEFAULT,NULL}, \
     .flags=UID_MULTIEDIT,.minimum=0,.maximum=INT32_MAX,.choices=CHOICES,.choice_count=SCALAR_COUNT(CHOICES)},
#define SCALAR_BOOL(FIELD, ID, NAME, DEFAULT) \
    {.id=ID,.name=NAME,.category="行为",.description=NAME,.initial={UID_BOOL,DEFAULT,NULL}, \
     .flags=UID_MULTIEDIT,.maximum=1},
#define BASE_PROPERTIES(WIDTH, HEIGHT) \
            {.id="name",.name="(Name)",.category="标识",.description="生成代码中使用的控件名称。",.initial={UID_STRING,0,""}}, \
            SCALAR_NUMBER(x,"x","X","布局",0,-8192,8192) \
            SCALAR_NUMBER(y,"y","Y","布局",0,-8192,8192) \
            SCALAR_NUMBER(w,"width","宽度","布局",WIDTH,UID_MIN_CONTROL_SIZE,4096) \
            SCALAR_NUMBER(h,"height","高度","布局",HEIGHT,UID_MIN_CONTROL_SIZE,4096) \
            SCALAR_BOOL(visible,"visible","运行时初始可见",1) \
            SCALAR_BOOL(enabled,"enabled","运行时初始启用",1)
#define CONTROL(TYPE, ID, LEGACY, LABEL, PREFIX, WIDTH, HEIGHT, XL_DESC, C_DESC, XL_CREATE, C_CREATE, FIELDS, CHANGE) \
    { \
        uid_property_desc properties[] = { \
            BASE_PROPERTIES(WIDTH, HEIGHT) \
            FIELDS(SCALAR_NUMBER, SCALAR_COLOR, SCALAR_CHOICE) \
        }; \
        for (int i = 0; i < SCALAR_COUNT(properties); ++i) { \
            if (!strcmp(properties[i].id, "value.minInterval")) { \
                properties[i].validate = validate_interval; properties[i].user = c; \
            } else if (!strcmp(properties[i].id, "value.maxInterval")) properties[i].validate = validate_interval; \
        } \
        const uid_event_desc *event = CHANGE == 2 ? &range_change : CHANGE ? &change : NULL; \
        const uid_control_desc control = {sizeof(control), UID_API_VERSION, ID, LABEL, PREFIX, event ? event->id : "", \
            0, properties, SCALAR_COUNT(properties), event, event != NULL}; \
        int result = register_builtin_control(c, &control); \
        if (result != UID_OK) return result; \
    }
    UID_SCALAR_CONTROLS(CONTROL)
#undef CONTROL
#define SCROLL_VIEWPORT(FIELD, ID, NAME, GROUP, DEFAULT, MIN, MAX) \
    {.id=ID,.name=NAME,.category=GROUP,.description=NAME,.initial={UID_NUMBER,DEFAULT,NULL}, \
     .flags=UID_MULTIEDIT|UID_CUSTOM_EDITOR,.minimum=MIN,.maximum=MAX},
#define CONTROL(TYPE, ID, LEGACY, NAME, DESC, CREATE, HOST, XL_HOST) \
    { \
        const uid_property_desc properties[] = {BASE_PROPERTIES(260, 170) \
            UID_SCROLL_VIEWPORT_FIELDS(SCROLL_VIEWPORT) \
            UID_SCROLL_CHROME_FIELDS(SCALAR_NUMBER,SCALAR_COLOR,SCALAR_CHOICE,SCALAR_BOOL)}; \
        const uid_control_desc control = {sizeof(control), UID_API_VERSION, ID, #TYPE, #NAME, offset_change.id, \
            UID_CONTAINER, properties, SCALAR_COUNT(properties), &offset_change, 1}; \
        int result = register_builtin_control(c, &control); \
        if (result != UID_OK) return result; \
    }
    UID_SCROLL_CONTROLS(CONTROL)
#undef CONTROL
#undef SCROLL_VIEWPORT
#define DISPLAY_TEXT(KEY,LABEL,GROUP,TEXT,FLAGS) \
    {.id=KEY,.name=LABEL,.category=GROUP,.description=LABEL,.initial={UID_STRING,0,TEXT},.flags=FLAGS},
#define PATCH(P,KEY,LABEL) \
    DISPLAY_TEXT(KEY,LABEL,"贴图","",UID_CUSTOM_EDITOR) \
    UID_ARTWORK_CROP(SCALAR_NUMBER,P) UID_ARTWORK_SLICES(SCALAR_NUMBER,P) \
    SCALAR_COLOR(tint,P ".color",LABEL "着色",0xFFFFFFFFu) \
    SCALAR_CHOICE(mode,P ".mode",LABEL "平铺模式",0,patchModes)
    static const uid_choice loadingModes[]={{"圆弧",0},{"圆点",1}};
    static const uid_choice hotKeyModes[]={{"文字",0},{"键帽",1}};
    static const uid_choice curveModes[]={{"线性",0},{"阶梯",1},{"Hermite",2}};
    static const uid_choice curvePresets[]={{"通用",0},{"粒子",1}};
    static const uid_choice diffModes[]={{"并排",0},{"统一",1}};
#define FACTORY_TEXT(FIELD, KEY, LABEL, VALUE) DISPLAY_TEXT(KEY,LABEL,"文字",VALUE,UID_MULTIEDIT)
#define CONTROL(TYPE, NAME, W, H, DESC, FIELDS, FONT) \
    { \
        const uid_property_desc props[] = {BASE_PROPERTIES(W,H) \
            FIELDS(SCALAR_NUMBER, SCALAR_CHOICE, SCALAR_BOOL, FACTORY_TEXT)}; \
        const uid_control_desc control = {sizeof(control), UID_API_VERSION, "xui." #NAME, #TYPE, #NAME, "", \
            0, props, SCALAR_COUNT(props), NULL, 0}; \
        int result = register_builtin_control(c, &control); \
        if (result != UID_OK) return result; \
    }
    UID_FACTORY_CONTROLS(CONTROL)
#undef CONTROL
#undef FACTORY_TEXT
    const uid_property_desc progress_properties[]={BASE_PROPERTIES(180,24)
        UID_PROGRESS_NUMBERS(SCALAR_NUMBER)
        UID_PROGRESS_COLORS(SCALAR_COLOR)
        UID_PROGRESS_CHOICES(SCALAR_CHOICE)
        DISPLAY_TEXT("text.template","文字模板","文字","{value}%",UID_MULTIEDIT)
        PATCH("trackPatch","data.trackPatchSource","轨道贴图")
        PATCH("fillPatch","data.fillPatchSource","填充贴图")};
    const uid_property_desc step_properties[]={BASE_PROPERTIES(300,54)
        {.id="data.steps",.name="步骤",.category="数据",.description="添加、排列步骤并选择当前步骤。",
         .initial={UID_ARRAY,0,UID_STEP_INITIAL_ROWS},.flags=UID_CUSTOM_EDITOR,.validate=validate_step_rows},
        SCALAR_NUMBER(current,"data.current","当前步骤索引（从 0 开始）","数据",1,0,UID_STEP_MAX_STEPS-1)
        SCALAR_CHOICE(style,"behavior.style","样式",1,stepStyles)
        UID_STEP_NUMBERS(SCALAR_NUMBER)
        UID_STEP_COLORS(SCALAR_COLOR)};
    uid_property_desc qr_properties[]={BASE_PROPERTIES(140,140)
        DISPLAY_TEXT("data.value","二维码内容","数据",UID_QR_DEFAULT_VALUE,UID_CUSTOM_EDITOR)
        DISPLAY_TEXT("data.iconSource","中心图标","图标","",UID_CUSTOM_EDITOR)
        UID_ARTWORK_CROP(SCALAR_NUMBER,"icon")
        UID_QR_NUMBERS(SCALAR_NUMBER)
        UID_QR_COLORS(SCALAR_COLOR)};
    for (int i=0;i<SCALAR_COUNT(qr_properties);++i) {
        uid_property_desc *property=&qr_properties[i];
        if (!strcmp(property->id,"data.value")) property->validate=validate_qr_value;
        if (!strcmp(property->id,"behavior.minVersion")) property->validate=validate_qr_minimum;
        if (!strcmp(property->id,"behavior.maxVersion")) property->validate=validate_qr_maximum;
    }
    uid_property_desc image_properties[]={BASE_PROPERTIES(160,100)
        DISPLAY_TEXT("data.source","图片文件","图片","",UID_CUSTOM_EDITOR)
        UID_IMAGE_CROP(SCALAR_NUMBER) UID_IMAGE_DEST(SCALAR_NUMBER)
        UID_IMAGE_CHOICES(SCALAR_CHOICE) UID_IMAGE_COLORS(SCALAR_COLOR)};
    uid_property_desc canvas_properties[]={BASE_PROPERTIES(260,170)
        {.id="data.commands",.name="绘制命令",.category="画布",.description="按顺序绘制的图形、图片和文字",
         .initial={UID_ARRAY,0,UID_CANVAS_DEFAULT_COMMANDS},.flags=UID_CUSTOM_EDITOR,.validate=validate_canvas_commands},
        UID_CANVAS_FIELDS(SCALAR_NUMBER,SCALAR_COLOR,SCALAR_CHOICE,SCALAR_BOOL)};
    uid_property_desc chart_properties[]={BASE_PROPERTIES(320,210)
        DISPLAY_TEXT("text","图表标题","文字","Chart",UID_MULTIEDIT)
        SCALAR_NUMBER(fontSize,"fontSize","字号","文字",18,6,96)
        {.id="data.seriesList",.name="系列",.category="数据",.description="编辑系列顺序、图表类型和样式",
         .initial={UID_ARRAY,0,UID_CHART_INITIAL_SERIES},.flags=UID_CUSTOM_EDITOR,.validate=validate_chart_data},
        {.id="data.series",.name="数据点",.category="数据",.description="按系列编辑数据点并在图表中预览",
         .initial={UID_ARRAY,0,UID_CHART_INITIAL_POINTS},.flags=UID_CUSTOM_EDITOR,.validate=validate_chart_data,.user=(void*)1},
        UID_CHART_CHOICES(SCALAR_CHOICE) UID_CHART_BOOLS(SCALAR_BOOL)
        UID_CHART_INTS(SCALAR_NUMBER) UID_CHART_RANGES(SCALAR_NUMBER)
        UID_CHART_NUMBERS(SCALAR_NUMBER) UID_CHART_PADDING(SCALAR_NUMBER) UID_CHART_COLORS(SCALAR_COLOR)};
#define BAR_METRIC(FIELD,KEY,LABEL,STYLE,DEFAULT,MIN) SCALAR_NUMBER(FIELD,KEY,LABEL,"尺寸",DEFAULT,MIN,4096)
#define BAR_COLOR(FIELD,KEY,LABEL,STYLE,DEFAULT) SCALAR_COLOR(FIELD,KEY,LABEL,DEFAULT)
#define BAR_DATA(KIND,DEFAULT,LIMIT) \
    SCALAR_NUMBER(fontSize,"fontSize","字号","文字",18,6,96) \
    {.id="data.items",.name="条目",.category="数据",.description="编排条目并预览原生控件",.flags=UID_CUSTOM_EDITOR, \
     .initial={UID_ARRAY,0,DEFAULT},.validate=validate_bar_items,.user=(void*)(intptr_t)KIND}, \
    {.id="data.hoverIndex",.name="初始高亮索引",.category="数据",.description="-1 清除高亮，从 0 开始编号", \
     .initial={UID_NUMBER,-1,NULL},.minimum=-1,.maximum=LIMIT-1,.flags=UID_MULTIEDIT,.validate=validate_bar_hover},
    uid_property_desc toolbar_properties[]={BASE_PROPERTIES(340,38)
        BAR_DATA(UID_BAR_TOOLBAR,UID_TOOLBAR_INITIAL_ITEMS,XUI_TOOLBAR_ITEM_CAPACITY)
        SCALAR_CHOICE(iOrientation,"behavior.orientation","方向",0,orientationChoices)
        SCALAR_BOOL(overflow,"behavior.overflow","启用溢出菜单",1)
        UID_TOOLBAR_METRICS(BAR_METRIC) UID_TOOLBAR_COLORS(BAR_COLOR)};
    uid_property_desc statusbar_properties[]={BASE_PROPERTIES(360,28)
        BAR_DATA(UID_BAR_STATUS,UID_STATUSBAR_INITIAL_ITEMS,XUI_STATUSBAR_ITEM_CAPACITY)
        UID_STATUSBAR_METRICS(BAR_METRIC) UID_STATUSBAR_COLORS(BAR_COLOR)};
#define MENU_DATA(KEY,LABEL,DEFAULT,PART) \
    {.id=KEY,.name=LABEL,.category="数据",.description="在菜单编辑器中编排层级和命令",.flags=UID_CUSTOM_EDITOR, \
     .initial={UID_ARRAY,0,DEFAULT},.validate=validate_menu_part,.user=(void*)(intptr_t)PART},
#define MENU_INDEX(KEY,LABEL,LIMIT) \
    {.id=KEY,.name=LABEL,.category="数据",.description="-1 清除状态，从 0 开始编号", \
     .initial={UID_NUMBER,-1,NULL},.minimum=-1,.maximum=LIMIT-1,.flags=UID_MULTIEDIT,.validate=validate_bar_hover},
    uid_property_desc menubar_properties[]={BASE_PROPERTIES(340,30)
        MENU_DATA("data.items","菜单栏标题",UID_MENUBAR_INITIAL_ITEMS,UID_MENU_ITEMS)
        MENU_DATA("data.menus","菜单命令",UID_MENUBAR_INITIAL_MENUS,UID_MENU_MENUS)
        MENU_DATA("data.submenus","子菜单",UID_MENUBAR_INITIAL_SUBMENUS,UID_MENU_SUBMENUS)
        MENU_INDEX("data.hoverIndex","悬停预览索引",XUI_MENUBAR_ITEM_CAPACITY)
        MENU_INDEX("data.openIndex","展开预览索引",XUI_MENUBAR_ITEM_CAPACITY)
        UID_MENUBAR_METRICS(BAR_METRIC) UID_MENUBAR_COLORS(BAR_COLOR)};
    uid_property_desc menu_properties[]={BASE_PROPERTIES(210,132)
        MENU_DATA("data.items","菜单命令",UID_MENU_INITIAL_ITEMS,UID_MENU_ITEMS)
        MENU_DATA("data.submenus","子菜单",UID_MENU_INITIAL_SUBMENUS,UID_MENU_SUBMENUS)
        MENU_INDEX("data.hoverIndex","悬停预览索引",XUI_MENU_ITEM_CAPACITY)
        SCALAR_BOOL(previewOpen,"behavior.previewOpen","在设计画布展开",1)
        UID_MENU_METRICS(BAR_METRIC) UID_MENU_COLORS(BAR_COLOR)};
    uid_property_desc popup_properties[]={BASE_PROPERTIES(260,180)
        {.id="data.content",.name="内容标签",.category="数据",.description="在没有子控件时显示的标签与布局",
         .flags=UID_CUSTOM_EDITOR,.initial={UID_ARRAY,0,UID_POPUP_INITIAL_CONTENT},.validate=validate_popup_labels},
        SCALAR_BOOL(open,"behavior.open","在设计画布展开",1)
        UID_POPUP_FLAGS(SCALAR_BOOL) UID_POPUP_CHOICES(SCALAR_CHOICE)
        UID_POPUP_SCROLL(SCALAR_NUMBER) UID_POPUP_METRICS(SCALAR_NUMBER)
        UID_POPUP_PANEL_COLORS(BAR_COLOR) UID_POPUP_SCROLL_COLORS(BAR_COLOR)};
    uid_property_desc tip_properties[]={BASE_PROPERTIES(220,48)
        {.id="text.text",.name="提示文字",.category="文字",.description="消息提示显示的文字",
         .initial={UID_STRING,0,UID_MSGTIP_TEXT},.flags=UID_MULTIEDIT},
        SCALAR_BOOL(open,"behavior.open","在设计画布显示",1)
        {.id="behavior.type",.name="内置图标",.category="行为",.description="未选择自定义图片时使用的图标",
         .initial={UID_NUMBER,0,NULL},.minimum=-1,.maximum=3,.choices=tipTypes,.choice_count=SCALAR_COUNT(tipTypes),.flags=UID_MULTIEDIT},
        SCALAR_NUMBER(duration,"behavior.duration","显示时间（秒）","行为",UID_MSGTIP_DURATION,0,86400)
        {.id="data.iconSource",.name="自定义图标",.category="数据",.description="选择图片并设置裁剪范围",
         .initial={UID_STRING,0,""},.flags=UID_CUSTOM_EDITOR},
#define TIP_CROP(KEY,LABEL,FIELD) SCALAR_NUMBER(FIELD,KEY,LABEL,"图标",0,0,32768)
        UID_WINDOW_ICON_CROP(TIP_CROP)
#undef TIP_CROP
        UID_MSGTIP_METRICS(SCALAR_NUMBER) UID_MSGTIP_COLORS(BAR_COLOR)};
#define INPUT_STRING(KEY,NAME,GROUP,DEFAULT,FLAGS) {.id=KEY,.name=NAME,.category=GROUP,.initial={UID_STRING,0,DEFAULT},.flags=FLAGS},
#define INPUT_INT(KEY,NAME,GROUP,DEFAULT,MAX) {.id=KEY,.name=NAME,.category=GROUP,.initial={UID_NUMBER,DEFAULT,NULL}, \
        .minimum=0,.maximum=MAX,.validate=validate_bar_hover,.flags=UID_MULTIEDIT},
#define INPUT_COLOR(FIELD,KEY,NAME,STYLE,DEFAULT) SCALAR_COLOR(FIELD,KEY,NAME,DEFAULT)
#define INPUT_METRIC(FIELD,KEY,NAME,STYLE,DEFAULT,MIN,MAX) SCALAR_NUMBER(FIELD,KEY,NAME,"尺寸",DEFAULT,MIN,MAX)
#define INPUT_FONT SCALAR_NUMBER(fontSize,"fontSize","字号","文字",18,6,144)
#define INPUT_MENU {.id="data.menuTitles",.name="右键菜单标题",.category="数据",.initial={UID_ARRAY,0,"[]"}, \
        .flags=UID_CUSTOM_EDITOR,.validate=validate_input_titles},
    uid_property_desc tag_properties[]={BASE_PROPERTIES(220,34) INPUT_FONT INPUT_MENU
        {.id="data.tags",.name="初始标签",.category="数据",.initial={UID_ARRAY,0,UID_TAG_INITIAL},
         .flags=UID_CUSTOM_EDITOR,.validate=validate_tag_items},
        INPUT_STRING("text.inputText","输入文字","文字","",UID_MULTIEDIT)
        INPUT_STRING("text.placeholder","占位文字","文字",UID_TAG_PLACEHOLDER,UID_MULTIEDIT)
        INPUT_INT("text.maxLength","最大字节数","文字",0,UID_MAX_TEXT)
        INPUT_INT("behavior.maxTags","最大标签数","行为",0,XUI_TAG_INPUT_TAG_CAPACITY)
        UID_TAG_METRICS(INPUT_METRIC)
        UID_TAG_BASE_COLORS(INPUT_COLOR) UID_TAG_EXTENDED_COLORS(INPUT_COLOR)};
    uid_property_desc numeric_properties[]={BASE_PROPERTIES(150,30) INPUT_FONT INPUT_MENU
        INPUT_STRING("text.placeholder","占位文字","文字",UID_NUMERIC_PLACEHOLDER,UID_MULTIEDIT)
        INPUT_STRING("text.rawText","原始文字","文字","",UID_MULTIEDIT)
        SCALAR_NUMBER(min,"value.min","最小值","数值",0,-1e9,1e9)
        SCALAR_NUMBER(max,"value.max","最大值","数值",100,-1e9,1e9)
        {.id="value.value",.name="初始值与范围",.category="数值",.initial={UID_NUMBER,25,NULL},
         .minimum=-1e9,.maximum=1e9,.flags=UID_CUSTOM_EDITOR},
        SCALAR_NUMBER(step,"value.step","步长","数值",1,0.000000001,1e9)
        SCALAR_BOOL(integer,"value.integer","整数模式",0)
        INPUT_INT("value.precision","小数位数","数值",2,9)
        SCALAR_BOOL(readonly,"behavior.readonly","只读",0)
        SCALAR_BOOL(spinner,"behavior.spinnerVisible","显示步进按钮",1)
        SCALAR_BOOL(raw,"behavior.textOverride","使用原始文字",0)
        UID_NUMERIC_METRICS(INPUT_METRIC)
        UID_NUMERIC_BASE_COLORS(INPUT_COLOR) UID_NUMERIC_EXTENDED_COLORS(INPUT_COLOR) UID_NUMERIC_SPINNER_COLORS(INPUT_COLOR)};
    uid_property_desc text_edit_properties[]={BASE_PROPERTIES(280,160) INPUT_FONT INPUT_MENU
        INPUT_STRING("data.text","多行内容","数据",UID_TEXT_INITIAL,UID_CUSTOM_EDITOR)
        INPUT_STRING("text.placeholder","占位文字","文字",UID_TEXT_PLACEHOLDER,UID_MULTIEDIT)
        INPUT_INT("text.maxLength","最大字节数","文字",0,UID_MAX_TEXT)
        INPUT_STRING("find.pattern","查找设置","查找","",UID_CUSTOM_EDITOR)
        INPUT_STRING("find.replacement","替换文字","查找","",UID_MULTIEDIT)
        SCALAR_CHOICE(preview,"find.previewMode","查找预览",0,findModes)
#define FIND_FLAG(KEY,NAME,FLAG,DEFAULT) {.id=KEY,.name=NAME,.category="查找",.initial={UID_BOOL,DEFAULT,NULL},.flags=UID_MULTIEDIT,.maximum=1},
        UID_TEXT_FIND_FLAGS(FIND_FLAG)
#undef FIND_FLAG
#define FIND_OFFSET(KEY,NAME) {.id=KEY,.name=NAME,.category="查找",.initial={UID_NUMBER,0,NULL}, \
        .maximum=UID_MAX_TEXT,.validate=validate_bar_hover,.flags=UID_HIDDEN},
        FIND_OFFSET("find.startOffset","查找起点")
        FIND_OFFSET("find.rangeStart","查找范围起点")
        FIND_OFFSET("find.rangeEnd","查找范围终点")
#undef FIND_OFFSET
        SCALAR_BOOL(readonly,"behavior.readonly","只读",0)
        SCALAR_BOOL(wrap,"behavior.wordWrap","自动换行",1)
        SCALAR_BOOL(lines,"behavior.lineNumbers","显示行号",1)
        SCALAR_CHOICE(window,"behavior.findWindow","查找窗口",0,findWindows)
        INPUT_INT("value.selectionStart","选区起点（字节）","数值",0,UID_MAX_TEXT)
        INPUT_INT("value.selectionEnd","选区终点（字节）","数值",0,UID_MAX_TEXT)
        SCALAR_NUMBER(scrollX,"value.scrollX","水平滚动","视口",0,0,1048576)
        SCALAR_NUMBER(scrollY,"value.scrollY","垂直滚动","视口",0,0,1048576)
        UID_TEXT_METRICS(INPUT_METRIC)
        UID_TEXT_BASE_COLORS(INPUT_COLOR) UID_TEXT_EXTENDED_COLORS(INPUT_COLOR) UID_TEXT_GUTTER_COLORS(INPUT_COLOR)};
#undef INPUT_STRING
#undef INPUT_INT
#undef INPUT_COLOR
#undef INPUT_METRIC
#undef INPUT_FONT
#undef INPUT_MENU
#define NAV_NUMBER(KEY,LABEL,STYLE,INITIAL,MIN,MAX) SCALAR_NUMBER(metric,KEY,LABEL,"尺寸",INITIAL,MIN,MAX)
#define NAV_COLOR(KEY,LABEL,STYLE,INITIAL) SCALAR_COLOR(color,KEY,LABEL,INITIAL)
#define NAV_TEXT(KEY,LABEL,INITIAL) {.id=KEY,.name=LABEL,.category="文字",.initial={UID_STRING,0,INITIAL},.flags=UID_MULTIEDIT},
#define NAV_INT(KEY,LABEL,INITIAL,MIN,MAX,FLAGS) {.id=KEY,.name=LABEL,.category="数据",.initial={UID_NUMBER,INITIAL,NULL}, \
    .minimum=MIN,.maximum=MAX,.flags=FLAGS,.validate=validate_bar_hover},
#define NAV_FONT SCALAR_NUMBER(fontSize,"fontSize","字号","文字",18,10,96)
    uid_property_desc page_properties[]={BASE_PROPERTIES(320,34) NAV_FONT
        NAV_INT("data.pageCount","总页数",12,0,INT32_MAX,UID_MULTIEDIT)
        SCALAR_BOOL(total,"behavior.useTotal","由条数计算总页数",0)
        NAV_INT("data.totalCount","总条数",120,0,INT32_MAX,UID_MULTIEDIT)
        NAV_INT("data.pageSize","每页条数",10,1,INT32_MAX,UID_MULTIEDIT)
        NAV_INT("data.current","初始页码",1,0,INT32_MAX,UID_MULTIEDIT)
        NAV_INT("data.windowSize","可见页码数",5,1,32,UID_MULTIEDIT)
        NAV_TEXT("text.first","首页按钮","<<") NAV_TEXT("text.last","末页按钮",">>")
        NAV_TEXT("text.prev","上一页按钮","<") NAV_TEXT("text.next","下一页按钮",">")
        UID_PAGE_METRICS(NAV_NUMBER) UID_PAGE_COLORS(NAV_COLOR) UID_NAV_FOCUS(NAV_COLOR,"page")};
    uid_property_desc carousel_properties[]={BASE_PROPERTIES(260,150) NAV_FONT
        {.id="data.carouselPages",.name="轮播页面",.category="数据",.initial={UID_ARRAY,0,UID_CAROUSEL_PAGES},
         .flags=UID_CUSTOM_EDITOR,.validate=sections_valid,.user=(void*)(intptr_t)UID_SECTION_CAROUSEL},
        NAV_INT("data.pageCount","页面数量",3,1,XUI_CAROUSEL_MAX_PAGES,UID_CUSTOM_EDITOR)
        NAV_INT("data.current","初始页面",0,0,XUI_CAROUSEL_MAX_PAGES-1,UID_MULTIEDIT)
        SCALAR_BOOL(loop,"behavior.loop","循环播放",1)
        SCALAR_BOOL(autoPlay,"behavior.autoPlay","自动播放",0)
        SCALAR_NUMBER(interval,"behavior.autoInterval","播放间隔（秒）","行为",3,0.01,86400)
        SCALAR_BOOL(dots,"behavior.showIndicators","显示指示点",1)
        SCALAR_BOOL(hover,"behavior.arrowsOnHover","悬停时显示箭头",1)
        UID_CAROUSEL_METRICS(NAV_NUMBER) UID_CAROUSEL_COLORS(NAV_COLOR) UID_NAV_FOCUS(NAV_COLOR,"carousel")};
    uid_property_desc breadcrumb_properties[]={BASE_PROPERTIES(260,32) NAV_FONT
        {.id="data.items",.name="路径层级",.category="数据",.initial={UID_ARRAY,0,UID_BREADCRUMB_ITEMS},
         .flags=UID_CUSTOM_EDITOR,.validate=breadcrumb_valid},
        NAV_TEXT("text.separator","分隔符","/")
        {.id="data.separatorIconSource",.name="分隔图标",.category="图像",.initial={UID_STRING,0,""},.flags=UID_CUSTOM_EDITOR},
        SCALAR_NUMBER(x,"separatorIcon.x","裁剪起点 X","图像",0,0,INT32_MAX)
        SCALAR_NUMBER(y,"separatorIcon.y","裁剪起点 Y","图像",0,0,INT32_MAX)
        SCALAR_NUMBER(w,"separatorIcon.w","裁剪宽度","图像",0,0,INT32_MAX)
        SCALAR_NUMBER(h,"separatorIcon.h","裁剪高度","图像",0,0,INT32_MAX)
        SCALAR_NUMBER(size,"metrics.separatorIconSize","分隔图标尺寸","尺寸",12,0,4096)
        UID_BREADCRUMB_COLORS(NAV_COLOR) UID_BREADCRUMB_METRICS(NAV_NUMBER)};
#undef NAV_NUMBER
#undef NAV_COLOR
#undef NAV_TEXT
#undef NAV_INT
#undef NAV_FONT
    static const uid_choice pickerPlacement[]={{"自动",0},{"下方",1},{"上方",2}};
#define PICKER_COLOR(KEY,LABEL,STYLE,INITIAL) SCALAR_COLOR(color,KEY,LABEL,INITIAL)
    static const uid_choice radioAlignment[]={{"左对齐",272},{"居中",273},{"右对齐",274}};
    static const uid_choice radioOrientation[]={{"横向",XUI_ORIENTATION_HORIZONTAL},{"纵向",XUI_ORIENTATION_VERTICAL}};
#define SEL_TEXT(KEY,LABEL,INITIAL) {.id=KEY,.name=LABEL,.category="文字",.initial={UID_STRING,0,INITIAL},.flags=UID_MULTIEDIT},
#define SEL_COLOR(KEY,LABEL,INITIAL) SCALAR_COLOR(color,KEY,LABEL,INITIAL)
#define SEL_METRIC(KEY,LABEL,INITIAL) SCALAR_NUMBER(metric,KEY,LABEL,"尺寸",INITIAL,0,4096)
#define SEL_CROP(KEY,LABEL,INITIAL) {.id=KEY,.name=LABEL,.category="指示器裁剪",.initial={UID_NUMBER,INITIAL,NULL}, \
    .flags=UID_CUSTOM_EDITOR,.minimum=0,.maximum=32768},
#define SEL_INDICATOR \
        SCALAR_BOOL(atlas,"behavior.useBuiltinAtlas","使用内置指示器",1) \
        {.id="data.indicatorSource",.name="指示器图片",.category="指示器裁剪",.initial={UID_STRING,0,""},.flags=UID_CUSTOM_EDITOR}, \
        UID_INDICATOR_RECTS(SEL_CROP)
#define SEL_RADIO_APPEARANCE \
        SCALAR_CHOICE(align,"text.flags","文字对齐",272,radioAlignment) \
        SEL_METRIC("metrics.indicatorSize","指示器尺寸",16) \
        UID_SELECTION_TEXT_COLORS(SEL_COLOR) UID_RADIO_COLORS(SEL_COLOR)
    const uid_property_desc radio_properties[]={BASE_PROPERTIES(132,28)
        SCALAR_NUMBER(fontSize,"fontSize","字号","文字",18,10,96)
        SEL_TEXT("text","标签文字","Radio") SCALAR_BOOL(checked,"checked","初始选中",0)
        SEL_INDICATOR SEL_RADIO_APPEARANCE SEL_METRIC("metrics.gap","指示器与标签间距",7)};
    const uid_property_desc toggle_properties[]={BASE_PROPERTIES(148,30)
        SCALAR_NUMBER(fontSize,"fontSize","字号","文字",18,10,96)
        SEL_TEXT("text","标签文字","Toggle") SCALAR_BOOL(checked,"checked","初始开启",0)
        SEL_TEXT("text.uncheckedText","关闭时文字","Off") SEL_TEXT("text.checkedText","开启时文字","On")
        SEL_INDICATOR UID_SELECTION_TEXT_COLORS(SEL_COLOR) UID_TOGGLE_COLORS(SEL_COLOR) UID_TOGGLE_INNER(SEL_COLOR)
        UID_TOGGLE_METRICS(SEL_METRIC)};
    const uid_property_desc card_properties[]={BASE_PROPERTIES(168,88)
        SCALAR_BOOL(checked,"checked","初始选中",0)
        UID_CARD_MINIMUM(SEL_METRIC) UID_CARD_PADDING(SEL_METRIC) UID_CARD_METRICS(SEL_METRIC)
        UID_CARD_COLORS(SEL_COLOR) UID_CARD_STATE_COLORS(SEL_COLOR)};
    const uid_property_desc group_properties[]={BASE_PROPERTIES(180,96)
        SCALAR_NUMBER(fontSize,"fontSize","字号","文字",18,10,96)
        SCALAR_CHOICE(orientation,"behavior.orientation","排列方向",XUI_ORIENTATION_VERTICAL,radioOrientation)
        {.id="data.options",.name="单选选项",.category="数据",.initial={UID_ARRAY,0,UID_RADIO_OPTIONS},
         .flags=UID_CUSTOM_EDITOR,.validate=radio_options_valid},
        {.id="data.selected",.name="初始选中索引",.category="数据",.initial={UID_NUMBER,0,NULL},
         .minimum=-1,.maximum=UID_MAX_NODES-1,.flags=UID_MULTIEDIT,.validate=validate_bar_hover},
        SEL_INDICATOR SEL_RADIO_APPEARANCE SEL_METRIC("metrics.gap","选项间距",8)
        SEL_METRIC("metrics.indicatorTextGap","指示器与标签间距",7)};
#undef SEL_RADIO_APPEARANCE
#undef SEL_INDICATOR
#undef SEL_CROP
#undef SEL_METRIC
#undef SEL_COLOR
#undef SEL_TEXT
    static const uid_choice comboModes[]={{"仅选择",0},{"可输入",1}};
    uid_property_desc combo_properties[]={BASE_PROPERTIES(180,30)
        SCALAR_NUMBER(fontSize,"fontSize","字号","文字",18,10,96)
        {.id="data.items",.name="下拉选项",.category="数据",.initial={UID_ARRAY,0,UID_COMBO_ITEMS},
         .flags=UID_CUSTOM_EDITOR,.validate=combo_items_valid},
        {.id="data.menuTitles",.name="右键菜单标题",.category="数据",.initial={UID_ARRAY,0,"[]"},
         .flags=UID_CUSTOM_EDITOR,.validate=validate_input_titles},
        {.id="data.selected",.name="初始选中索引",.category="数据",.initial={UID_NUMBER,0,NULL},
         .minimum=-1,.maximum=XUI_COMBOBOX_ITEM_CAPACITY-1,.flags=UID_CUSTOM_EDITOR,.validate=validate_bar_hover},
        {.id="data.selectedValue",.name="初始选中值",.category="数据",.initial={UID_NUMBER,1,NULL},
         .minimum=INT32_MIN,.maximum=INT32_MAX,.flags=UID_CUSTOM_EDITOR,.validate=validate_bar_hover},
        {.id="data.noSelection",.name="无初始选项",.category="数据",.initial={UID_BOOL,0,NULL},
         .minimum=0,.maximum=1,.flags=UID_HIDDEN},
        {.id="text.inputText",.name="初始输入文字",.category="文字",.initial={UID_STRING,0,""},.flags=UID_MULTIEDIT},
        {.id="text.placeholder",.name="占位文字",.category="文字",.initial={UID_STRING,0,"Select or type"},.flags=UID_MULTIEDIT},
        {.id="text.maxLength",.name="最大输入字节数",.category="文字",.initial={UID_NUMBER,0,NULL},
         .minimum=0,.maximum=INT32_MAX,.flags=UID_MULTIEDIT,.validate=validate_bar_hover},
        SCALAR_BOOL(byValue,"behavior.useValue","按节点值选中",0)
        SCALAR_CHOICE(mode,"behavior.mode","输入方式",0,comboModes)
        SCALAR_BOOL(open,"behavior.open","初始展开弹层",0)
        SCALAR_CHOICE(placement,"behavior.popupPlacement","弹层位置",0,pickerPlacement)
        SCALAR_NUMBER(row,"metrics.itemHeight","选项高度","尺寸",24,0,4096)
        SCALAR_NUMBER(border,"metrics.borderWidth","边框宽度","尺寸",1,0,128)
        SCALAR_NUMBER(height,"metrics.popupHeight","弹层高度","尺寸",0,0,4096)
        SCALAR_NUMBER(max,"metrics.popupMaxHeight","弹层最大高度","尺寸",240,0,4096)
        UID_COMBO_COLORS(PICKER_COLOR)};
    static const uid_choice gridDescriptions[]={{"无",0},{"悬停提示",1},{"说明面板",2},{"提示和面板",3}};
    static const uid_choice gridEditModes[]={{"仅显示",0},{"快速编辑",1},{"立即编辑",2}};
    uid_property_desc grid_properties[]={BASE_PROPERTIES(300,220)
        SCALAR_NUMBER(fontSize,"fontSize","字号","文字",18,10,96)
        {.id="data.properties",.name="分类与属性列表",.category="数据",.initial={UID_ARRAY,0,UID_GRID_DEFAULT},
         .flags=UID_CUSTOM_EDITOR,.validate=grid_rows_valid},
        {.id="data.selected",.name="初始选中属性（从 0 开始）",.category="数据",.initial={UID_NUMBER,0,NULL},
         .minimum=-1,.maximum=XUI_PROPERTY_GRID_PROPERTY_CAPACITY-1,.flags=UID_MULTIEDIT,.validate=validate_bar_hover},
        SCALAR_CHOICE(description,"behavior.descriptionMode","说明方式",1,gridDescriptions)
        SCALAR_CHOICE(edit,"behavior.editMode","编辑方式",1,gridEditModes)
        SCALAR_CHOICE(scrollbar,"behavior.scrollbarMode","滚动条样式",0,scrollModeChoices)
#define NUMBER(KEY,LABEL,GROUP,DEFAULT,MIN,MAX) SCALAR_NUMBER(number,KEY,LABEL,GROUP,DEFAULT,MIN,MAX)
        UID_GRID_NUMBERS(NUMBER)
#undef NUMBER
#define COLOR(FIELD,KEY,LABEL,TOKEN,DEFAULT) SCALAR_COLOR(FIELD,KEY,LABEL,DEFAULT)
        UID_GRID_COLORS(COLOR)
#undef COLOR
#define COLOR(KEY,LABEL,TOKEN,DEFAULT) SCALAR_COLOR(color,KEY,LABEL,DEFAULT)
        UID_GRID_SCROLL_COLORS(COLOR)
#undef COLOR
        SCALAR_COLOR(row,"appearance.rowColor","默认行背景",0xFFFFFFFFu)
        SCALAR_COLOR(text,"appearance.textColor","默认文字",0x233246FFu)
    };
    static const uid_choice code_eol[]={{"自动",XUI_CODE_EOL_AUTO},{"LF",XUI_CODE_EOL_LF},
        {"CRLF",XUI_CODE_EOL_CRLF},{"CR",XUI_CODE_EOL_CR}};
    static const uid_choice code_number_sizing[]={{"按边栏配置",0},{"自动宽度",1},{"固定宽度",2}};
    static const uid_choice code_number_align[]={{"左对齐",XUI_TEXT_ALIGN_LEFT},
        {"居中",XUI_TEXT_ALIGN_CENTER},{"右对齐",XUI_TEXT_ALIGN_RIGHT}};
    static const uid_event_desc code_change={"textChanged","代码内容变化","传入修改的字节范围和文档版本。",
        UID_NUMBER,{UID_NUMBER,UID_NUMBER}};
    const uid_property_desc code_edit_properties[]={BASE_PROPERTIES(360,220)
        {.id="data.text",.name="代码内容",.category="数据",.initial={UID_STRING,0,UID_CODE_INITIAL},.flags=UID_CUSTOM_EDITOR},
#define ROWS(KEY,LABEL,GROUP,DEFAULT,PART) {.id=KEY,.name=LABEL,.category=GROUP,.initial={UID_ARRAY,0,DEFAULT}, \
        .flags=UID_CUSTOM_EDITOR,.validate=validate_code_rows,.user=(void*)(intptr_t)PART},
        ROWS("data.markers","行标记","数据",UID_CODE_MARKER_ROWS,UID_CODE_MARKERS)
        ROWS("data.indicators","文本标示","数据",UID_CODE_INDICATOR_ROWS,UID_CODE_INDICATORS)
        ROWS("data.diagnostics","诊断信息","数据",UID_CODE_DIAGNOSTIC_ROWS,UID_CODE_DIAGNOSTICS)
        ROWS("data.margins","编辑器边栏","数据","[]",UID_CODE_MARGINS)
        ROWS("data.selections","初始选区","数据",UID_CODE_SELECTION_ROWS,UID_CODE_SELECTIONS)
        ROWS("data.folds","折叠范围","数据",UID_CODE_FOLD_ROWS,UID_CODE_FOLDS)
        ROWS("data.menuTitles","右键菜单文字","数据","[]",UID_CODE_MENUS)
        ROWS("data.styles","代码样式","主题",UID_CODE_STYLE_ROWS,UID_CODE_STYLES)
        ROWS("data.tokenStyles","语法着色映射","主题",UID_CODE_TOKEN_ROWS,UID_CODE_TOKENS)
#undef ROWS
        {.id="text.language",.name="语言",.category="文字",.initial={UID_STRING,0,"c"},.flags=UID_MULTIEDIT},
        {.id="find.pattern",.name="查找设置",.category="查找",.initial={UID_STRING,0,""},.flags=UID_CUSTOM_EDITOR},
        {.id="find.replacement",.name="替换文字",.category="查找",.initial={UID_STRING,0,""},.flags=UID_MULTIEDIT},
        SCALAR_CHOICE(find,"find.previewMode","查找结果",0,findModes)
        SCALAR_CHOICE(window,"behavior.findWindow","查找窗口",0,findWindows)
#define CODE_FIND(KEY,NAME,FLAG,DEFAULT) {.id=KEY,.name=NAME,.category="查找",.initial={UID_BOOL,DEFAULT,NULL},.flags=UID_MULTIEDIT,.maximum=1},
        UID_TEXT_FIND_FLAGS(CODE_FIND)
#undef CODE_FIND
#define CODE_FIND_OFFSET(FIELD,ID,NAME,GROUP,DEFAULT,MIN,MAX) \
        {.id=ID,.name=NAME,.category=GROUP,.initial={UID_NUMBER,DEFAULT,NULL},.flags=UID_HIDDEN,.minimum=MIN,.maximum=MAX},
        UID_CODE_FIND_NUMBERS(CODE_FIND_OFFSET)
#undef CODE_FIND_OFFSET
        UID_CODE_BOOL_FIELDS(SCALAR_BOOL)
        UID_CODE_NUMBER_FIELDS(SCALAR_NUMBER)
        SCALAR_CHOICE(eol,"behavior.eolMode","换行格式",XUI_CODE_EOL_LF,code_eol)
        SCALAR_CHOICE(sizing,"metrics.lineNumberSizing","行号宽度",0,code_number_sizing)
        SCALAR_CHOICE(align,"metrics.lineNumberAlign","行号对齐",XUI_TEXT_ALIGN_RIGHT,code_number_align)
#define CODE_COLOR(KEY,LABEL,DEFAULT) {.id=KEY,.name=LABEL,.category="主题",.initial={UID_COLOR,DEFAULT,NULL},.flags=UID_MULTIEDIT,.maximum=UINT32_MAX},
        UID_CODE_COLORS(CODE_COLOR)
#undef CODE_COLOR
    };
    static const uid_event_desc joystick_change={"valueChanged","摇杆轴变化","传入水平轴和垂直轴。",UID_NUMBER,{UID_NUMBER}};
    static const uid_event_desc inventory_events[]={
        {"selectionChanged","槽位选中","传入槽位索引。",UID_NUMBER,{0}},
        {"activated","激活槽位","传入槽位索引和输入来源。",UID_NUMBER,{UID_NUMBER}}
    };
    static const uid_choice inventory_modes[]={{"不选中",0},{"单选",1},{"多选",2}};
    const uid_property_desc joystick_properties[]={BASE_PROPERTIES(132,132)
#define JOYSTICK_AXIS(FIELD,ID,NAME,GROUP,DEFAULT,MIN,MAX) \
        {.id=ID,.name=NAME,.category=GROUP,.description="打开摇杆预览，修改轴值会切换到轴输入。", \
         .initial={UID_NUMBER,DEFAULT,NULL},.flags=UID_CUSTOM_EDITOR|UID_MULTIEDIT,.minimum=MIN,.maximum=MAX},
        UID_JOYSTICK_AXES(JOYSTICK_AXIS)
#undef JOYSTICK_AXIS
        UID_JOYSTICK_METRICS(SCALAR_NUMBER)
        UID_JOYSTICK_COLORS(SCALAR_COLOR)
        SCALAR_BOOL(atlas,"behavior.useBuiltinAtlas","使用内置贴图",1)
        {.id="data.channels",.name="方向通道",.category="数值",.initial={UID_ARRAY,0,UID_JOYSTICK_CHANNELS},.flags=UID_CUSTOM_EDITOR},
#define IMAGE(PART,SOURCE,LABEL,PREFIX) \
        {.id=SOURCE,.name=LABEL,.category="图片",.initial={UID_STRING,0,""},.flags=UID_CUSTOM_EDITOR}, \
        UID_ARTWORK_CROP(SCALAR_NUMBER,PREFIX)
        UID_JOYSTICK_IMAGES(IMAGE)
#undef IMAGE
    };
    const uid_property_desc inventory_properties[]={BASE_PROPERTIES(264,196)
        SCALAR_NUMBER(fontSize,"fontSize","字号","文字",18,6,144)
        {.id="data.slots",.name="槽位与物品",.category="数据",.initial={UID_ARRAY,0,UID_INVENTORY_INITIAL},.flags=UID_CUSTOM_EDITOR},
        {.id="data.selectedSlots",.name="初始选区",.category="数据",.initial={UID_ARRAY,0,UID_INVENTORY_SELECTED},.flags=UID_CUSTOM_EDITOR},
        SCALAR_NUMBER(count,"data.slotCount","槽位总数","数据",24,0,UID_INVENTORY_MAX_SLOTS)
        SCALAR_NUMBER(current,"data.current","当前槽位（从 0 开始）","数据",0,-1,UID_INVENTORY_MAX_SLOTS-1)
        SCALAR_NUMBER(columns,"metrics.columns","列数（0 为自动）","尺寸",0,0,UID_INVENTORY_MAX_SLOTS)
        UID_INVENTORY_METRICS(SCALAR_NUMBER)
        UID_INVENTORY_COLORS(SCALAR_COLOR)
        SCALAR_CHOICE(mode,"behavior.selectionMode","选择模式",1,inventory_modes)
        SCALAR_BOOL(tooltip,"behavior.tooltipVisible","悬停提示",1)
        SCALAR_BOOL(split,"behavior.previewSplitOpen","运行时打开拆分弹窗",0)
        SCALAR_NUMBER(splitSlot,"value.previewSplitSlot","拆分槽位（从 0 开始）","行为",1,0,UID_INVENTORY_MAX_SLOTS-1)
        SCALAR_NUMBER(splitX,"value.previewSplitX","拆分窗口 X","行为",0,-32768,32768)
        SCALAR_NUMBER(splitY,"value.previewSplitY","拆分窗口 Y","行为",0,-32768,32768)
#define GAMEPAD_FLAG(BIT,KEY,LABEL,DEFAULT) {.id=KEY,.name=LABEL,.category="手柄",.initial={UID_BOOL,DEFAULT,NULL},.flags=UID_MULTIEDIT,.maximum=1},
        UID_INVENTORY_GAMEPAD_FLAGS(GAMEPAD_FLAG)
#undef GAMEPAD_FLAG
#define BUTTON(FIELD,KEY,LABEL,DEFAULT) SCALAR_NUMBER(FIELD,KEY,LABEL,"手柄",DEFAULT,0,INT32_MAX)
        UID_INVENTORY_BUTTONS(BUTTON)
#undef BUTTON
    };
    static const uid_choice graph_routes[]={{"自动",0},{"直线",1},{"直角",2},{"贝塞尔曲线",3}};
    const uid_property_desc flow_properties[]={BASE_PROPERTIES(420,260)
#define GRAPH_ROWS(KEY,LABEL,DEFAULT) {.id=KEY,.name=LABEL,.category="数据",.initial={UID_ARRAY,0,DEFAULT}, \
        .flags=UID_CUSTOM_EDITOR,.validate=validate_graph_rows},
        GRAPH_ROWS("data.nodes","流程节点",UID_FLOW_NODES)
        GRAPH_ROWS("data.ports","节点端口",UID_FLOW_PORTS)
        GRAPH_ROWS("data.nodeConfigs","节点配置",UID_FLOW_CONFIGS)
        GRAPH_ROWS("data.edges","节点连线",UID_FLOW_EDGES)
        GRAPH_ROWS("data.diagnostics","流程诊断",UID_FLOW_DIAGNOSTICS)
        {.id="data.selectedNode",.name="初始选中节点",.category="数据",.initial={UID_STRING,0,"condition"},.flags=UID_MULTIEDIT},
        {.id="data.selectedEdge",.name="初始选中连线",.category="数据",.initial={UID_STRING,0,"e_llm_condition"},.flags=UID_MULTIEDIT},
        SCALAR_NUMBER(panX,"value.panX","水平平移","视口",28,-10000000,10000000)
        SCALAR_NUMBER(panY,"value.panY","垂直平移","视口",24,-10000000,10000000)
        SCALAR_NUMBER(scale,"value.zoom","视口缩放","视口",.85,.05,8)
        SCALAR_NUMBER(history,"behavior.commandHistoryLimit","命令历史上限","行为",128,1,65536)
        SCALAR_CHOICE(route,"behavior.defaultRoute","默认走线",0,graph_routes)
#define GRAPH_COLOR(FIELD,KEY,LABEL,STYLE,FLOW,WORKFLOW) SCALAR_COLOR(FIELD,KEY,LABEL,FLOW)
        UID_GRAPH_COLORS(GRAPH_COLOR)
#undef GRAPH_COLOR
    };
    const uid_property_desc workflow_properties[]={BASE_PROPERTIES(460,280)
        GRAPH_ROWS("data.nodeTypes","节点类型",UID_WORKFLOW_TYPES)
        GRAPH_ROWS("data.typePorts","类型端口",UID_WORKFLOW_PORTS)
        GRAPH_ROWS("data.configFields","配置字段",UID_WORKFLOW_FIELDS)
        GRAPH_ROWS("data.nodes","工作流节点",UID_WORKFLOW_NODES)
        GRAPH_ROWS("data.nodeConfigs","节点配置",UID_WORKFLOW_CONFIGS)
        GRAPH_ROWS("data.edges","节点连线",UID_WORKFLOW_EDGES)
        GRAPH_ROWS("data.variables","工作流变量",UID_WORKFLOW_VARIABLES)
        GRAPH_ROWS("data.diagnostics","流程诊断","[]")
#undef GRAPH_ROWS
        {.id="data.selectedNode",.name="初始选中节点",.category="数据",.initial={UID_STRING,0,"condition"},.flags=UID_MULTIEDIT},
        {.id="data.selectedEdge",.name="初始选中连线",.category="数据",.initial={UID_STRING,0,""},.flags=UID_MULTIEDIT},
        SCALAR_NUMBER(panX,"value.panX","水平平移","视口",20,-10000000,10000000)
        SCALAR_NUMBER(panY,"value.panY","垂直平移","视口",90,-10000000,10000000)
        SCALAR_NUMBER(scale,"value.zoom","视口缩放","视口",.75,.05,8)
        SCALAR_NUMBER(history,"behavior.commandHistoryLimit","命令历史上限","行为",128,1,65536)
        SCALAR_CHOICE(route,"behavior.defaultRoute","默认走线",0,graph_routes)
#define GRAPH_COLOR(FIELD,KEY,LABEL,STYLE,FLOW,WORKFLOW) SCALAR_COLOR(FIELD,KEY,LABEL,WORKFLOW)
        UID_GRAPH_COLORS(GRAPH_COLOR)
#undef GRAPH_COLOR
    };
    static const uid_choice document_modes[]={
        {"排版预览",XUI_DOC_VISUAL},{"Markdown 源码",XUI_DOC_SOURCE_TEXT},{"实时 Markdown",XUI_DOC_LIVE_MARKDOWN}
    };
#define MARKDOWN_PROPERTIES(MODE) BASE_PROPERTIES(360,220) \
        {.id="data.markdown",.name="Markdown 内容",.category="数据",.initial={UID_STRING,0,UID_MARKDOWN_INITIAL},.flags=UID_CUSTOM_EDITOR}, \
        SCALAR_CHOICE(mode,"behavior.displayMode","显示模式",MODE,document_modes) \
        SCALAR_NUMBER(zoom,"value.documentZoom","文档缩放","视口",1,UID_MARKDOWN_ZOOM_MIN,UID_MARKDOWN_ZOOM_MAX)
    const uid_property_desc document_view_properties[]={MARKDOWN_PROPERTIES(XUI_DOC_VISUAL)};
    const uid_property_desc document_editor_properties[]={MARKDOWN_PROPERTIES(XUI_DOC_LIVE_MARKDOWN)
        SCALAR_BOOL(readOnly,"behavior.readonly","只读",0)};
#undef MARKDOWN_PROPERTIES
    uid_property_desc terminal_properties[]={BASE_PROPERTIES(340,200)
        SCALAR_NUMBER(fontSize,"fontSize","字号","文字",18,10,96)
        {.id="data.text",.name="终端内容",.category="数据",.initial={UID_STRING,0,UID_TERMINAL_TEXT},.flags=UID_CUSTOM_EDITOR},
        {.id="data.findText",.name="初始查找",.category="数据",.initial={UID_STRING,0,""},.flags=UID_MULTIEDIT},
#define ROWS(KEY,LABEL,PART) {.id=KEY,.name=LABEL,.category="数据",.initial={UID_ARRAY,0,"[]"}, \
        .flags=UID_CUSTOM_EDITOR,.validate=terminal_rows_valid,.user=(void*)(intptr_t)PART},
        ROWS("data.palette","ANSI 调色板",UID_TERMINAL_PALETTE)
        ROWS("data.selection","初始选区",UID_TERMINAL_SELECTION)
        ROWS("data.menuTitles","右键菜单标题",UID_TERMINAL_MENU)
#undef ROWS
#define METRIC(FIELD,KEY,LABEL,INITIAL,MIN,MAX) SCALAR_NUMBER(FIELD,KEY,LABEL,"尺寸",INITIAL,MIN,MAX)
        UID_TERMINAL_METRICS(METRIC)
#undef METRIC
#define COLOR(FIELD,KEY,LABEL,TOKEN,INITIAL) SCALAR_COLOR(FIELD,KEY,LABEL,INITIAL)
        UID_TERMINAL_COLORS(COLOR)
#undef COLOR
#define FLAG(FIELD,KEY,LABEL) SCALAR_BOOL(FIELD,KEY,LABEL,0)
        UID_TERMINAL_FLAGS(FLAG)
#undef FLAG
        SCALAR_NUMBER(xOffset,"value.scrollX","初始水平滚动","视口",0,0,XUI_LAYOUT_UNBOUNDED)
        SCALAR_NUMBER(yOffset,"value.scrollY","初始垂直滚动","视口",0,0,XUI_LAYOUT_UNBOUNDED)
    };
    uid_property_desc timeline_properties[]={BASE_PROPERTIES(360,220)
        SCALAR_NUMBER(fontSize,"fontSize","字号","文字",18,10,96)
#define ROWS(KEY,LABEL,PART,DEFAULT) \
        {.id=KEY,.name=LABEL,.category="数据",.initial={UID_ARRAY,0,DEFAULT},.flags=UID_CUSTOM_EDITOR, \
         .validate=timeline_rows_valid,.user=(void*)(intptr_t)PART},
        ROWS("data.timelineLayers","图层",UID_TIMELINE_LAYERS,UID_TIMELINE_LAYER_ROWS)
        ROWS("data.timelineFrames","关键帧与普通帧",UID_TIMELINE_FRAMES,UID_TIMELINE_FRAME_ROWS)
        ROWS("data.timelineSpans","区段",UID_TIMELINE_SPANS,UID_TIMELINE_SPAN_ROWS)
        ROWS("data.selection","初始选区",UID_TIMELINE_SELECTION,UID_TIMELINE_SELECTION_ROWS)
        ROWS("data.menuTitles","右键菜单文字",UID_TIMELINE_MENUS,"[]")
#undef ROWS
#define NUMBER(KEY,LABEL,GROUP,DEFAULT,MIN,MAX) SCALAR_NUMBER(number,KEY,LABEL,GROUP,DEFAULT,MIN,MAX)
        UID_TIMELINE_NUMBERS(NUMBER)
#undef NUMBER
        SCALAR_CHOICE(scrollbar,"behavior.scrollbarMode","滚动条样式",0,scrollModeChoices)
        SCALAR_BOOL(visibility,"behavior.visibilityFeature","显示图层可见按钮",1)
        SCALAR_BOOL(lock,"behavior.lockFeature","显示图层锁定按钮",1)
#define COLOR(FIELD,KEY,LABEL,STYLE,DEFAULT) SCALAR_COLOR(FIELD,KEY,LABEL,DEFAULT)
        UID_TIMELINE_COLORS(COLOR)};
#undef COLOR
    static const uid_choice messageSources[]={{"窗体内消息",UID_MESSAGE_ROWS},{"导入文本",UID_MESSAGE_TEXT},{"文件",UID_MESSAGE_FILE}};
    uid_property_desc message_properties[]={BASE_PROPERTIES(300,220)
        SCALAR_NUMBER(fontSize,"fontSize","字号","文字",18,10,96)
        {.id="data.sourceMode",.name="消息来源",.category="数据",.initial={UID_NUMBER,UID_MESSAGE_ROWS,NULL},
         .flags=UID_MULTIEDIT,.minimum=UID_MESSAGE_ROWS,.maximum=UID_MESSAGE_FILE,
         .choices=messageSources,.choice_count=SCALAR_COUNT(messageSources)},
        {.id="data.messages",.name="消息列表",.category="数据",.initial={UID_ARRAY,0,UID_MESSAGE_DEFAULT_ROWS},
         .flags=UID_CUSTOM_EDITOR,.validate=message_rows_valid},
        DISPLAY_TEXT("data.importText","导入文本","数据",UID_MESSAGE_DEFAULT_TEXT,UID_CUSTOM_EDITOR)
        DISPLAY_TEXT("data.sourcePath","消息文件","数据","",UID_CUSTOM_EDITOR)
        SCALAR_BOOL(autoScroll,"behavior.autoScroll","新增消息时滚动到底部",1)
        {.id="data.selected",.name="初始消息索引（从 0 开始）",.category="数据",.initial={UID_NUMBER,1,NULL},
         .flags=UID_MULTIEDIT,.minimum=-1,.maximum=INT32_MAX,.validate=validate_bar_hover},
        SCALAR_NUMBER(scroll,"value.scrollY","初始垂直滚动","视口",0,0,XUI_LAYOUT_UNBOUNDED)
#define METRIC(FIELD,KEY,LABEL,DEFAULT) SCALAR_NUMBER(FIELD,KEY,LABEL,"尺寸",DEFAULT,0,XUI_LAYOUT_UNBOUNDED)
        UID_MESSAGE_METRICS(METRIC)
#undef METRIC
#define COLOR(FIELD,KEY,LABEL,STYLE,DEFAULT) SCALAR_COLOR(FIELD,KEY,LABEL,DEFAULT)
        UID_MESSAGE_COLORS(COLOR)};
#undef COLOR
    static const uid_choice cascaderTrigger[]={{"点击",0},{"悬停",1}};
    uid_property_desc cascader_properties[]={BASE_PROPERTIES(190,30)
        SCALAR_NUMBER(fontSize,"fontSize","字号","文字",18,10,96)
        {.id="data.items",.name="层级选项",.category="数据",.initial={UID_ARRAY,0,UID_CASCADER_DEFAULT_ITEMS},
         .flags=UID_CUSTOM_EDITOR,.validate=cascader_items_valid},
        {.id="data.selectedPath",.name="初始路径",.category="数据",.initial={UID_NUMBER,3,NULL},
         .minimum=-1,.maximum=INT32_MAX,.flags=UID_CUSTOM_EDITOR,.validate=validate_bar_hover},
        {.id="text.placeholder",.name="占位文字",.category="文字",.initial={UID_STRING,0,"Select path"},.flags=UID_MULTIEDIT},
        {.id="text.separator",.name="路径显示分隔符",.category="文字",.initial={UID_STRING,0,"/"},.flags=UID_MULTIEDIT},
        SCALAR_BOOL(levels,"behavior.showAllLevels","显示完整路径",1)
        SCALAR_BOOL(clear,"behavior.clearable","允许清空",1)
        SCALAR_BOOL(any,"behavior.selectAnyLevel","允许选择任意层级",0)
        SCALAR_CHOICE(trigger,"behavior.expandTrigger","展开分支方式",0,cascaderTrigger)
        SCALAR_BOOL(open,"behavior.open","初始展开弹层",0)
        SCALAR_CHOICE(placement,"behavior.popupPlacement","弹层位置",0,pickerPlacement)
        SCALAR_NUMBER(row,"metrics.itemHeight","选项高度","尺寸",24,0,4096)
        SCALAR_NUMBER(col,"metrics.columnWidth","列宽","尺寸",150,0,4096)
        SCALAR_NUMBER(height,"metrics.popupHeight","弹层高度","尺寸",0,0,4096)
        SCALAR_NUMBER(max,"metrics.popupMaxHeight","弹层最大高度","尺寸",240,0,4096)
        SCALAR_NUMBER(border,"metrics.borderWidth","边框宽度","尺寸",1,0,128)
        UID_CASCADER_COLORS(PICKER_COLOR)};
    uid_property_desc color_picker_properties[]={BASE_PROPERTIES(190,30)
        SCALAR_NUMBER(fontSize,"fontSize","字号","文字",18,10,96)
        SCALAR_COLOR(value,"value.color","初始颜色",UID_COLOR_DEFAULT)
        SCALAR_BOOL(hex,"value.useHex","使用十六进制颜色",0)
        {.id="value.hex",.name="十六进制颜色",.category="文字",.initial={UID_STRING,0,"#317ED6FF"},
         .flags=UID_MULTIEDIT,.validate=picker_hex_valid},
        {.id="data.palette",.name="预设色板",.category="数据",.initial={UID_ARRAY,0,UID_COLOR_PALETTE},
         .flags=UID_CUSTOM_EDITOR,.validate=color_palette_valid},
        SCALAR_BOOL(alpha,"behavior.alphaEnabled","编辑透明度",1)
        SCALAR_BOOL(open,"behavior.open","初始展开弹层",0)
        SCALAR_CHOICE(placement,"behavior.popupPlacement","弹层位置",0,pickerPlacement)
        SCALAR_NUMBER(w,"metrics.popupWidth","弹层宽度","尺寸",260,0,4096)
        SCALAR_NUMBER(h,"metrics.popupHeight","弹层高度","尺寸",250,0,4096)
        SCALAR_NUMBER(border,"metrics.borderWidth","边框宽度","尺寸",1,0,128)
        UID_PICKER_COLORS(PICKER_COLOR,"colorpicker") UID_PICKER_BORDER(PICKER_COLOR,"colorpicker")
        UID_PICKER_ARROWS(PICKER_COLOR,"colorpicker",0x2A5C88FFu,0x8694A4B4u) UID_COLOR_BUTTONS(PICKER_COLOR)
        UID_PICKER_POPUP_COLORS(PICKER_COLOR,"colorpicker") UID_PICKER_SEPARATOR(PICKER_COLOR,"colorpicker")};
    static const uid_choice dateModes[]={{"日期",0},{"时间",1},{"日期时间",2},{"日期范围",3},{"时间范围",4},{"日期时间范围",5}};
    static const uid_choice weekdays[]={{"周日",0},{"周一",1},{"周二",2},{"周三",3},{"周四",4},{"周五",5},{"周六",6}};
#define DATE_FIELD(KEY,LABEL,INITIAL) {.id=KEY,.name=LABEL,.category="日期和时间",.initial={UID_STRING,0,INITIAL},.flags=UID_CUSTOM_EDITOR},
#define DATE_TEXT(KEY,LABEL,INITIAL) {.id=KEY,.name=LABEL,.category="文字",.initial={UID_STRING,0,INITIAL},.flags=UID_MULTIEDIT},
    uid_property_desc date_picker_properties[]={BASE_PROPERTIES(190,30)
        SCALAR_NUMBER(fontSize,"fontSize","字号","文字",18,10,96)
        SCALAR_CHOICE(mode,"behavior.mode","选择模式",0,dateModes)
        SCALAR_BOOL(hasValue,"value.hasValue","设置初始值",1)
        DATE_FIELD("value.value","初始值",UID_DATE_VALUE)
        DATE_FIELD("value.rangeStart","范围起点",UID_DATE_VALUE)
        DATE_FIELD("value.rangeEnd","范围终点",UID_DATE_RANGE_END)
        DATE_FIELD("value.defaultRangeSpan","默认跨度","1d")
        SCALAR_BOOL(hasMin,"limits.hasMin","启用最小值",0)
        DATE_FIELD("limits.min","最小值",UID_DATE_MINIMUM)
        SCALAR_BOOL(hasMax,"limits.hasMax","启用最大值",0)
        DATE_FIELD("limits.max","最大值",UID_DATE_MAXIMUM)
        SCALAR_BOOL(nullable,"behavior.nullable","允许空值",1)
        SCALAR_BOOL(seconds,"behavior.showSecond","显示秒",0)
        SCALAR_CHOICE(weekday,"behavior.firstDayOfWeek","每周第一天",1,weekdays)
        SCALAR_BOOL(open,"behavior.open","初始展开弹层",0)
        DATE_TEXT("text.format","显示格式","yyyy-mm-dd")
        DATE_TEXT("text.rangeSeparator","范围分隔符"," - ")
        SCALAR_CHOICE(placement,"behavior.popupPlacement","弹层位置",0,pickerPlacement)
        SCALAR_NUMBER(w,"metrics.popupWidth","弹层宽度","尺寸",280,0,4096)
        SCALAR_NUMBER(h,"metrics.popupHeight","弹层高度","尺寸",300,0,4096)
        SCALAR_NUMBER(border,"metrics.borderWidth","边框宽度","尺寸",1,0,128)
        UID_PICKER_COLORS(PICKER_COLOR,"datepicker") UID_PICKER_BORDER(PICKER_COLOR,"datepicker")
        UID_PICKER_ARROWS(PICKER_COLOR,"datepicker",0x3C5268FFu,0x96A2AEFFu)
        UID_PICKER_POPUP_COLORS(PICKER_COLOR,"datepicker") UID_DATE_POPUP_STATUS(PICKER_COLOR) UID_PICKER_SEPARATOR(PICKER_COLOR,"datepicker")};
#undef DATE_TEXT
#undef DATE_FIELD
#undef PICKER_COLOR
    uid_property_desc file_dialog_properties[]={BASE_PROPERTIES(760,520)
        {.id="text.title",.name="标题",.category="文字",.initial={UID_STRING,0,UID_FILE_DIALOG_TITLE},.flags=UID_MULTIEDIT},
        {.id="text.initialDir",.name="初始目录",.category="文字",.initial={UID_STRING,0,"."},.flags=UID_MULTIEDIT},
        {.id="text.fileName",.name="初始文件名",.category="文字",.initial={UID_STRING,0,""},.flags=UID_MULTIEDIT},
#define FILE_ROWS(KEY,NAME,DEFAULT,PART) {.id=KEY,.name=NAME,.category="数据", \
        .initial={UID_ARRAY,0,DEFAULT},.flags=UID_CUSTOM_EDITOR,.validate=validate_file_dialog_rows,.user=(void*)(intptr_t)PART},
        FILE_ROWS("data.filter","文件类型",UID_FILE_DIALOG_FILTERS,UID_FILE_FILTERS)
        FILE_ROWS("data.roots","示例常用位置",UID_FILE_DIALOG_ROOTS,UID_FILE_ROOTS)
        FILE_ROWS("data.entries","示例文件列表",UID_FILE_DIALOG_ENTRIES,UID_FILE_ENTRIES)
        FILE_ROWS("data.buttonTitles","按钮与标签文字","[]",UID_FILE_CAPTIONS)
#undef FILE_ROWS
        {.id="data.selectedFilter",.name="初始文件类型索引",.category="数据",.initial={UID_NUMBER,0,NULL},
         .minimum=0,.maximum=UID_FILE_DIALOG_LIMIT-1,.flags=UID_MULTIEDIT,.validate=validate_bar_hover},
        {.id="data.hoverEntry",.name="预览悬停条目索引",.category="数据",.initial={UID_NUMBER,1,NULL},
         .minimum=-1,.maximum=UID_FILE_DIALOG_LIMIT-1,.flags=UID_MULTIEDIT,.validate=validate_bar_hover},
        SCALAR_BOOL(open,"behavior.open","在设计画布显示",1)
        SCALAR_BOOL(modal,"behavior.modal","模态对话框",1)
        SCALAR_BOOL(pathEdit,"behavior.pathEditMode","路径编辑模式",0)
        SCALAR_BOOL(showRoots,"behavior.showRoots","显示常用位置",1)
        SCALAR_CHOICE(mode,"behavior.mode","对话框用途",1,fileModes)
#define FILE_METRIC(FIELD,KEY,NAME,DEFAULT,MIN,MAX) SCALAR_NUMBER(FIELD,KEY,NAME,"尺寸",DEFAULT,MIN,MAX)
        UID_FILE_DIALOG_METRICS(FILE_METRIC)
#undef FILE_METRIC
        UID_FILE_DIALOG_COLORS(SCALAR_COLOR)};
    uid_property_desc msgbox_properties[]={BASE_PROPERTIES(320,190)
        {.id="text.title",.name="标题",.category="文字",.initial={UID_STRING,0,UID_MSGBOX_TITLE},.flags=UID_MULTIEDIT},
        {.id="text.message",.name="正文",.category="文字",.initial={UID_STRING,0,UID_MSGBOX_MESSAGE},.flags=UID_CUSTOM_EDITOR},
        SCALAR_BOOL(open,"behavior.open","在设计画布显示",1)
        SCALAR_BOOL(modal,"behavior.modal","模态对话框",1)
        {.id="behavior.type",.name="内置图标",.category="行为",.initial={UID_NUMBER,0,NULL},
         .minimum=-1,.maximum=3,.choices=tipTypes,.choice_count=SCALAR_COUNT(tipTypes),.flags=UID_MULTIEDIT},
        SCALAR_CHOICE(buttons,"behavior.buttons","按钮组合",0,msgboxModes)
        {.id="data.buttonTitles",.name="预设按钮文字",.category="数据",
         .flags=UID_CUSTOM_EDITOR,.initial={UID_ARRAY,0,"[]"},.validate=validate_msgbox_buttons},
        {.id="data.customButtons",.name="自定义按钮",.category="数据",
         .flags=UID_CUSTOM_EDITOR,.initial={UID_ARRAY,0,UID_MSGBOX_CUSTOM},.validate=validate_msgbox_buttons,.user=(void*)1},
        {.id="data.iconSource",.name="自定义图标",.category="数据",.description="选择图片并设置裁剪范围",
         .initial={UID_STRING,0,""},.flags=UID_CUSTOM_EDITOR},
#define MSGBOX_CROP(KEY,LABEL,FIELD) SCALAR_NUMBER(FIELD,KEY,LABEL,"图标",0,0,32768)
        UID_WINDOW_ICON_CROP(MSGBOX_CROP)
#undef MSGBOX_CROP
        UID_MSGBOX_METRICS(SCALAR_NUMBER) UID_MSGBOX_RATIO(SCALAR_NUMBER)
        UID_MSGBOX_COLORS(BAR_COLOR) UID_MSGBOX_BORDER(BAR_COLOR)};
    uid_property_desc toast_properties[]={BASE_PROPERTIES(320,170)
        {.id="text.title",.name="默认标题",.category="文字",.initial={UID_STRING,0,UID_TOAST_TITLE},.flags=UID_MULTIEDIT},
        {.id="text.message",.name="默认正文",.category="文字",.initial={UID_STRING,0,UID_TOAST_MESSAGE},.flags=UID_MULTIEDIT},
        {.id="data.toasts",.name="通知队列",.category="数据",.description="编排通知和预览堆叠效果",
         .initial={UID_ARRAY,0,UID_TOAST_INITIAL_QUEUE},.flags=UID_CUSTOM_EDITOR,.validate=validate_toast_queue},
        SCALAR_BOOL(open,"behavior.open","在设计画布显示",1)
        SCALAR_NUMBER(duration,"behavior.duration","默认显示时间（秒）","行为",4,0,86400)
        UID_TOAST_CHOICES(SCALAR_CHOICE)
        UID_TOAST_METRICS(SCALAR_NUMBER)
        {.id="metrics.maxVisible",.name="最大可见数量",.category="尺寸",.description="0 表示按视口空间决定",
         .initial={UID_NUMBER,0,NULL},.minimum=0,.maximum=XUI_TOAST_VISIBLE_CAPACITY,.flags=UID_MULTIEDIT,
         .validate=validate_bar_hover},
        UID_TOAST_COLORS(SCALAR_COLOR)};
#undef MENU_INDEX
#undef MENU_DATA
#undef BAR_DATA
#undef BAR_COLOR
#undef BAR_METRIC
    const uid_event_desc bar_event={.id="itemSelected",.name="激活条目",.description="传入条目索引和命令值",
        .argument_kind=UID_NUMBER,.additional_argument_kinds={UID_NUMBER}};
    const uid_event_desc popup_event={.id="openChanged",.name="打开状态变化",.description="打开时传入 1，关闭时传入 0",
        .argument_kind=UID_BOOL};
    const uid_event_desc tip_event={.id="dismissed",.name="提示关闭",.description="超时关闭时传入 1，主动关闭时传入 0",
        .argument_kind=UID_BOOL};
    const uid_event_desc date_event={.id="valueChanged",.name="日期变化",.description="传入日期或范围、结束值和选择模式",
        .argument_kind=UID_NUMBER,.additional_argument_kinds={UID_NUMBER,UID_NUMBER}};
    const uid_event_desc selection_checked={.id="checkedChanged",.name="选中状态变化",.argument_kind=UID_BOOL};
    const uid_event_desc group_changed={.id="selectionChanged",.name="单选项变化",.argument_kind=UID_NUMBER};
    const uid_event_desc combo_events[]={
        {.id="selectionChanged",.name="选项变化",.description="传入选项索引和选项值",
         .argument_kind=UID_NUMBER,.additional_argument_kinds={UID_NUMBER}},
        {.id="textChanged",.name="输入文字变化",.description="传入当前输入文字",.argument_kind=UID_STRING}
    };
    const uid_event_desc grid_events[]={
        {.id="valueChanged",.name="属性值变化",.description="传入索引、属性 ID、新值和编辑类型",
         .argument_kind=UID_NUMBER,.additional_argument_kinds={UID_STRING,UID_STRING,UID_NUMBER}},
        {.id="selectionChanged",.name="选中属性变化",.description="传入索引与属性 ID",
         .argument_kind=UID_NUMBER,.additional_argument_kinds={UID_STRING}},
        {.id="valueValidating",.name="属性值校验",.description="提交前传入索引、属性 ID、拟提交值和编辑类型。返回 0 拒绝提交，返回 1 接受。",
         .argument_kind=UID_NUMBER,.additional_argument_kinds={UID_STRING,UID_STRING,UID_NUMBER}},
        {.id="actionRequested",.name="自定义属性操作",.description="打开文件、图片或自定义编辑器时传入索引、属性 ID 和单元格的界面坐标。返回 1 表示已处理，返回 0 交由控件处理。",
         .argument_kind=UID_NUMBER,.additional_argument_kinds={UID_STRING,UID_ARRAY}}
    };
    const uid_event_desc document_activated={.id="activated",.name="激活文档内容",
        .description="传入文档节点和资源地址",.argument_kind=UID_NUMBER,.additional_argument_kinds={UID_STRING}};
    const uid_event_desc terminal_events[]={
        {.id="resized",.name="网格尺寸变化",.argument_kind=UID_NUMBER,.additional_argument_kinds={UID_NUMBER}},
        {.id="titleChanged",.name="终端标题变化",.argument_kind=UID_STRING},
        {.id="linkClicked",.name="点击终端链接",.argument_kind=UID_STRING}
    };
    const uid_event_desc timeline_events[]={
        {.id="currentFrameChanged",.name="播放头移动",.description="传入原帧和新帧",
         .argument_kind=UID_NUMBER,.additional_argument_kinds={UID_NUMBER}},
        {.id="frameClicked",.name="点击帧",.description="传入图层、帧、鼠标键及修饰键",
         .argument_kind=UID_NUMBER,.additional_argument_kinds={UID_NUMBER,UID_NUMBER,UID_NUMBER}},
        {.id="selectionChanged",.name="选区变化"}
    };
    const uid_event_desc message_event={.id="messageEvent",.name="消息交互",
        .description="消息的选择、点击、滚动、复制与折叠等原生事件",
        .argument_kind=UID_NUMBER,.additional_argument_kinds={UID_NUMBER}};
    const uid_event_desc cascader_event={.id="selectionChanged",.name="路径变化",
        .description="传入选中索引、各级节点值和路径深度",
        .argument_kind=UID_NUMBER,.additional_argument_kinds={UID_ARRAY,UID_NUMBER}};
    const uid_event_desc color_event={.id="colorChanged",.name="颜色变化",.description="传入 RGBA 颜色",
        .argument_kind=UID_COLOR};
    const uid_event_desc page_event={.id="pageChanged",.name="页面变化",.description="传入原页面与新页面索引",
        .argument_kind=UID_NUMBER,.additional_argument_kinds={UID_NUMBER}};
    const uid_event_desc path_event={.id="itemClicked",.name="点击路径项",.description="传入路径索引与命令值",
        .argument_kind=UID_NUMBER,.additional_argument_kinds={UID_NUMBER}};
    const uid_event_desc tag_event={.id="tagsChanged",.name="标签变化",.description="传入当前标签数",
        .argument_kind=UID_NUMBER};
    const uid_event_desc text_edit_event={.id="textChanged",.name="正文变化",.description="传入修改后的全文",
        .argument_kind=UID_STRING};
    const uid_event_desc file_dialog_event={.id="result",.name="文件对话框关闭",.description="传入关闭原因和选择路径",
        .argument_kind=UID_NUMBER,.additional_argument_kinds={UID_STRING}};
    const uid_event_desc msgbox_event={.id="result",.name="对话框关闭",.description="传入按钮返回值或关闭结果",
        .argument_kind=UID_NUMBER};
    const uid_event_desc toast_event={.id="dismissed",.name="通知关闭",.description="传入通知 ID 和关闭原因",
        .argument_kind=UID_NUMBER,.additional_argument_kinds={UID_NUMBER}};
    for (int i=0;i<SCALAR_COUNT(terminal_properties);++i) {
        uid_property_desc *property=&terminal_properties[i];
        if (!strcmp(property->id,"metrics.columns") || !strcmp(property->id,"metrics.rows") ||
            !strcmp(property->id,"metrics.scrollback") || !strcmp(property->id,"metrics.parseBudget"))
            property->validate=integer_valid;
    }
    for (int i=0;i<SCALAR_COUNT(chart_properties);++i) {
        uid_property_desc *property=&chart_properties[i];
        if (!strncmp(property->id,"viewport.",9)) {
            if (!strncmp(property->id,"viewport.min",12) || !strncmp(property->id,"viewport.max",12) ||
                !strcmp(property->id,chart_range_keys[0][4])) {
                property->validate=validate_chart_range;
                property->user=(void*)property->id;
            }
            property->flags|=UID_CUSTOM_EDITOR;
        } else if (!strcmp(property->id,"behavior.lodThreshold")) property->validate=validate_chart_lod;
    }
    const uid_control_desc displays[]={
        {sizeof(uid_control_desc),UID_API_VERSION,"xui.progress","Progress","progress","",0,
         progress_properties,SCALAR_COUNT(progress_properties),NULL,0},
        {sizeof(uid_control_desc),UID_API_VERSION,"xui.stepBar","StepBar","stepBar","",0,
         step_properties,SCALAR_COUNT(step_properties),NULL,0},
        {sizeof(uid_control_desc),UID_API_VERSION,"xui.qrCode","QrCode","qrCode","",0,
         qr_properties,SCALAR_COUNT(qr_properties),NULL,0},
        {sizeof(uid_control_desc),UID_API_VERSION,"xui.image","Image","image","",0,
         image_properties,SCALAR_COUNT(image_properties),NULL,0},
        {sizeof(uid_control_desc),UID_API_VERSION,"xui.canvas","Canvas","canvas","",0,
         canvas_properties,SCALAR_COUNT(canvas_properties),NULL,0},
        {sizeof(uid_control_desc),UID_API_VERSION,"xui.chart","Chart","chart","",0,
         chart_properties,SCALAR_COUNT(chart_properties),NULL,0},
        {sizeof(uid_control_desc),UID_API_VERSION,"xui.toolbar","Toolbar","toolbar","itemSelected",0,
         toolbar_properties,SCALAR_COUNT(toolbar_properties),&bar_event,1},
        {sizeof(uid_control_desc),UID_API_VERSION,"xui.statusBar","StatusBar","statusBar","itemSelected",0,
         statusbar_properties,SCALAR_COUNT(statusbar_properties),&bar_event,1},
        {sizeof(uid_control_desc),UID_API_VERSION,"xui.menuBar","MenuBar","menuBar","itemSelected",0,
         menubar_properties,SCALAR_COUNT(menubar_properties),&bar_event,1},
        {sizeof(uid_control_desc),UID_API_VERSION,"xui.menu","Menu","menu","itemSelected",0,
         menu_properties,SCALAR_COUNT(menu_properties),&bar_event,1},
        {sizeof(uid_control_desc),UID_API_VERSION,"xui.popup","Popup","popup","openChanged",UID_CONTAINER,
         popup_properties,SCALAR_COUNT(popup_properties),&popup_event,1},
        {sizeof(uid_control_desc),UID_API_VERSION,"xui.msgTip","MsgTip","msgTip","dismissed",0,
         tip_properties,SCALAR_COUNT(tip_properties),&tip_event,1},
        {sizeof(uid_control_desc),UID_API_VERSION,"xui.toast","Toast","toast","dismissed",0,
         toast_properties,SCALAR_COUNT(toast_properties),&toast_event,1},
        {sizeof(uid_control_desc),UID_API_VERSION,"xui.msgBox","MsgBox","msgBox","result",0,
         msgbox_properties,SCALAR_COUNT(msgbox_properties),&msgbox_event,1},
        {sizeof(uid_control_desc),UID_API_VERSION,"xui.fileDialog","FileDialog","fileDialog","result",0,
         file_dialog_properties,SCALAR_COUNT(file_dialog_properties),&file_dialog_event,1},
        {sizeof(uid_control_desc),UID_API_VERSION,"xui.datePicker","DatePicker","datePicker","valueChanged",0,
         date_picker_properties,SCALAR_COUNT(date_picker_properties),&date_event,1},
        {sizeof(uid_control_desc),UID_API_VERSION,"xui.radio","Radio","radio","checkedChanged",0,
         radio_properties,SCALAR_COUNT(radio_properties),&selection_checked,1},
        {sizeof(uid_control_desc),UID_API_VERSION,"xui.toggle","Toggle","toggle","checkedChanged",0,
         toggle_properties,SCALAR_COUNT(toggle_properties),&selection_checked,1},
        {sizeof(uid_control_desc),UID_API_VERSION,"xui.checkCard","CheckCard","checkCard","checkedChanged",UID_CONTAINER,
         card_properties,SCALAR_COUNT(card_properties),&selection_checked,1},
        {sizeof(uid_control_desc),UID_API_VERSION,"xui.radioGroup","RadioGroup","radioGroup","selectionChanged",UID_CONTAINER,
         group_properties,SCALAR_COUNT(group_properties),&group_changed,1},
        {sizeof(uid_control_desc),UID_API_VERSION,"xui.comboBox","ComboBox","comboBox","selectionChanged",0,
         combo_properties,SCALAR_COUNT(combo_properties),combo_events,SCALAR_COUNT(combo_events)},
        {sizeof(uid_control_desc),UID_API_VERSION,"xui.propertyGrid","PropertyGrid","propertyGrid","valueChanged",0,
         grid_properties,SCALAR_COUNT(grid_properties),grid_events,SCALAR_COUNT(grid_events)},
        {sizeof(uid_control_desc),UID_API_VERSION,"xui.terminal","Terminal","terminal","resized",0,
         terminal_properties,SCALAR_COUNT(terminal_properties),terminal_events,SCALAR_COUNT(terminal_events)},
        {sizeof(uid_control_desc),UID_API_VERSION,"xui.codeEdit","CodeEdit","codeEdit","textChanged",0,
         code_edit_properties,SCALAR_COUNT(code_edit_properties),&code_change,1},
        {sizeof(uid_control_desc),UID_API_VERSION,"xui.virtualJoystick","VirtualJoystick","virtualJoystick","valueChanged",0,
         joystick_properties,SCALAR_COUNT(joystick_properties),&joystick_change,1},
        {sizeof(uid_control_desc),UID_API_VERSION,"xui.inventoryGrid","InventoryGrid","inventoryGrid","selectionChanged",0,
         inventory_properties,SCALAR_COUNT(inventory_properties),inventory_events,SCALAR_COUNT(inventory_events)},
        {sizeof(uid_control_desc),UID_API_VERSION,"xui.flowGraph","FlowGraph","flowGraph",NULL,0,
         flow_properties,SCALAR_COUNT(flow_properties),NULL,0},
        {sizeof(uid_control_desc),UID_API_VERSION,"xui.workflow","Workflow","workflow",NULL,0,
         workflow_properties,SCALAR_COUNT(workflow_properties),NULL,0},
        {sizeof(uid_control_desc),UID_API_VERSION,"xui.documentView","DocumentView","documentView","activated",0,
         document_view_properties,SCALAR_COUNT(document_view_properties),&document_activated,1},
        {sizeof(uid_control_desc),UID_API_VERSION,"xui.documentEditor","DocumentEditor","documentEditor","activated",0,
         document_editor_properties,SCALAR_COUNT(document_editor_properties),&document_activated,1},
        {sizeof(uid_control_desc),UID_API_VERSION,"xui.timeLineView","TimeLineView","timeLineView","currentFrameChanged",0,
         timeline_properties,SCALAR_COUNT(timeline_properties),timeline_events,SCALAR_COUNT(timeline_events)},
        {sizeof(uid_control_desc),UID_API_VERSION,"xui.messageList","MessageList","messageList","messageEvent",0,
         message_properties,SCALAR_COUNT(message_properties),&message_event,1},
        {sizeof(uid_control_desc),UID_API_VERSION,"xui.cascader","Cascader","cascader","selectionChanged",0,
         cascader_properties,SCALAR_COUNT(cascader_properties),&cascader_event,1},
        {sizeof(uid_control_desc),UID_API_VERSION,"xui.colorPicker","ColorPicker","colorPicker","colorChanged",0,
         color_picker_properties,SCALAR_COUNT(color_picker_properties),&color_event,1},
        {sizeof(uid_control_desc),UID_API_VERSION,"xui.page","Page","page","pageChanged",0,
         page_properties,SCALAR_COUNT(page_properties),&page_event,1},
        {sizeof(uid_control_desc),UID_API_VERSION,"xui.carousel","Carousel","carousel","pageChanged",UID_CONTAINER,
         carousel_properties,SCALAR_COUNT(carousel_properties),&page_event,1},
        {sizeof(uid_control_desc),UID_API_VERSION,"xui.breadcrumb","Breadcrumb","breadcrumb","itemClicked",0,
         breadcrumb_properties,SCALAR_COUNT(breadcrumb_properties),&path_event,1},
        {sizeof(uid_control_desc),UID_API_VERSION,"xui.tagInput","TagInput","tagInput","tagsChanged",0,
         tag_properties,SCALAR_COUNT(tag_properties),&tag_event,1},
        {sizeof(uid_control_desc),UID_API_VERSION,"xui.numericInput","NumericInput","numericInput","valueChanged",0,
         numeric_properties,SCALAR_COUNT(numeric_properties),&change,1},
        {sizeof(uid_control_desc),UID_API_VERSION,"xui.textEdit","TextEdit","textEdit","textChanged",0,
         text_edit_properties,SCALAR_COUNT(text_edit_properties),&text_edit_event,1}
    };
    for (int i=0;i<SCALAR_COUNT(displays);++i) {
        int result=register_builtin_control(c,&displays[i]);
        if (result!=UID_OK) return result;
    }
#undef PATCH
#undef DISPLAY_TEXT
    const uid_property_desc widget_properties[] = {BASE_PROPERTIES(180, 116)
        SCALAR_COLOR(background,"appearance.backgroundColor","背景颜色",0xF7FBFFFFu)
        SCALAR_COLOR(border,"appearance.borderColor","边框颜色",0x6F87A4FFu)};
    const uid_control_desc widget = {sizeof(widget), UID_API_VERSION, "xui.widget", "Widget", "widget", "",
        UID_CONTAINER, widget_properties, SCALAR_COUNT(widget_properties), NULL, 0};
#undef BASE_PROPERTIES
#undef SCALAR_BOOL
#undef SCALAR_CHOICE
#undef SCALAR_COLOR
#undef SCALAR_NUMBER
#undef SCALAR_COUNT
    return register_builtin_control(c, &widget);
}

int uidRegisterBuiltins(uid_context *c) {
    static const char *types[] = {"xui.form",  "xui.panel",  "xui.label",
                                  "xui.input", "xui.button", "xui.checkbox", "xui.splitLayout", "xui.listView", "xui.tableGrid", "xui.dockPanel", "xui.hyperlink", "xui.tableView", "xui.treeView","xui.tabs","xui.accordion","xui.window"};
    static const char *names[] = {"Form", "Panel", "Label", "Input", "Button", "CheckBox", "SplitLayout", "ListView", "TableGrid", "DockPanel", "Hyperlink", "TableView", "TreeView","Tabs","Accordion","Window"};
    static const char *prefix[] = {"Form", "panel", "label", "input", "button", "checkBox", "split", "list", "grid", "dock", "hyperlink", "table", "tree","tabs","accordion","window"};
    static const uid_event_desc tableEvents[] = {
        {"selectionChanged","选择变化","传入行、列和选择模式。整行选择的列索引为 -1。",UID_NUMBER,{UID_NUMBER,UID_NUMBER}},
        {"sortChanged","排序请求","点击表头时传入从 0 开始的列索引和降序标记。",UID_NUMBER,{UID_NUMBER}},
        {"columnResized","列宽变化","拖动列分隔线时传入从 0 开始的列索引和应用限制后的宽度。",UID_NUMBER,{UID_NUMBER}},
        {"cellChanged","单元格提交","传入行、列、提交后的文本和单元格类型。",UID_NUMBER,{UID_NUMBER,UID_STRING,UID_NUMBER}},
        {"cellValidating","单元格校验","提交前传入行、列、拟提交文本和单元格类型。返回 0 拒绝提交，返回 1 接受。",UID_NUMBER,{UID_NUMBER,UID_STRING,UID_NUMBER}},
        {"editorRequested","自定义单元格编辑","传入行、列、原单元格和编辑器配置。返回 1 表示已处理，返回 0 交由控件处理。",UID_NUMBER,{UID_NUMBER,UID_ARRAY,UID_ARRAY}}
    };
    uid_property_desc p[UID_MAX_PROPERTIES];
    uid_control_desc d;
    uid_event_desc event;
    int i, n, r;
    for (i = 0; i < (int)(sizeof(types) / sizeof(types[0])); ++i) {
        n = 0;
#define PROP(ID, NAME, GROUP, HELP, VALUE, MIN, MAX, FLAGS)                                        \
    p[n++] = (uid_property_desc){ID, NAME, GROUP, HELP, VALUE, FLAGS, MIN, MAX, NULL, NULL, NULL, 0}
        PROP("name", "(Name)", "Identity", "Stable code name; display text is independent.",
             uidString(""), 0, 0, 0);
        PROP("x", "X", "Layout", "Position in the parent content slot.", uidNumber(0), -8192, 8192,
             i == 0 ? UID_HIDDEN : UID_MULTIEDIT);
        PROP("y", "Y", "Layout", "Position in the parent content slot.", uidNumber(0), -8192, 8192,
             i == 0 ? UID_HIDDEN : UID_MULTIEDIT);
        PROP("width", "Width", "Layout", "Design width, independent of canvas zoom.",
             uidNumber(i == 0   ? 800
                       : i == 11 ? 320
                       : i == 12 ? 220
                       : i == 14 || i == 15 ? 280
                       : i == 1 || i == 6 || i == 8 || i == 13 ? 300
                       : i == 9 ? 410
                       : i == 7 ? 240
                       : i == 2 || i == 10 ? 140
                                : 180),
             i == 0 ? UID_MIN_FORM_SIZE : UID_MIN_CONTROL_SIZE, 4096, UID_MULTIEDIT);
        PROP("height", "Height", "Layout", "Design height, independent of canvas zoom.",
             uidNumber(i == 0   ? 480
                       : i == 1 || i == 6 || i == 8 || i == 11 || i == 13 ? 180
                       : i == 14 || i == 15 ? 190
                       : i == 9 ? 260
                       : i == 7 ? 150
                       : i == 12 ? 160
                       : i == 10 ? 26
                                : 36),
             i == 0 ? UID_MIN_FORM_SIZE : UID_MIN_CONTROL_SIZE, 4096, UID_MULTIEDIT);
        if (i < 6) {
            PROP("text", "Text", "Appearance", "Displayed text / form title.",
             uidString(i == 0   ? "New Form"
                       : i == 2 ? "Label"
                       : i == 4 ? "Button"
                       : i == 5 ? "CheckBox"
                                : ""),
             0, 0, UID_MULTIEDIT);
            PROP("fontSize", "Font size", "Appearance", "Font size supplied by the host font resolver.",
             uidNumber(18), 10, 96, i == 0 ? UID_HIDDEN : UID_MULTIEDIT);
            PROP("textColor", "Text color", "Appearance", "RGBA color (#RRGGBBAA).",
             uidColor(0x233246FFu), 0, 4294967295.0, UID_HIDDEN);
        }
        PROP("visible", "Visible", "Behavior", "Initial runtime visibility.", uidBool(1), 0, 1,
             UID_MULTIEDIT);
        PROP("enabled", "Enabled", "Behavior", "Initial runtime enabled state.", uidBool(1), 0, 1,
             UID_MULTIEDIT);
        if (i == 5)
            PROP("checked", "Checked", "Behavior", "Initial checkbox state.", uidBool(0), 0, 1,
                 UID_MULTIEDIT);
        if (i == 6) {
            PROP("sideBySide", "左右分栏", "布局", "取消勾选可将窗格改为上下排列。",
                 uidBool(1), 0, 1, UID_MULTIEDIT);
            PROP("firstPanePercent", "第一栏占比 (%)", "布局", "旧双窗格设计的兼容字段。",
                 uidNumber(50), 10, 90, UID_HIDDEN);
            PROP("panes", "窗格", "布局", "编辑窗格名称、顺序、尺寸模式及其约束。",
                 uidArray("[]"), 0, 0, UID_CUSTOM_EDITOR);
            p[n - 1].validate = split_panes_valid;
            PROP("metrics.dividerSize", "分隔条占用宽度", "布局", "每条分隔条在布局中占用的尺寸。", uidNumber(3), 0, 256, UID_MULTIEDIT);
            PROP("metrics.dividerVisualSize", "分隔条可见宽度", "布局", "分隔线的可见尺寸。", uidNumber(3), 0, 256, UID_MULTIEDIT);
            PROP("metrics.dividerHitSize", "分隔条拖动范围", "布局", "可用鼠标拖动的区域大小。", uidNumber(12), 0, 256, UID_MULTIEDIT);
            PROP("appearance.dividerColor", "分隔条颜色", "外观", "分隔条的常态颜色。", uidColor(0xCAD6E4FFu), 0, 4294967295.0, UID_MULTIEDIT);
            PROP("appearance.hoverColor", "分隔条悬停颜色", "外观", "指针悬停时的颜色。", uidColor(0x8EA6C0FFu), 0, 4294967295.0, UID_MULTIEDIT);
            PROP("appearance.activeColor", "分隔条拖动颜色", "外观", "拖动时的颜色。", uidColor(0x317ED6FFu), 0, 4294967295.0, UID_MULTIEDIT);
            PROP("appearance.shadowColor", "分隔条拖动阴影", "外观", "拖动预览线颜色。", uidColor(0x317ED633u), 0, 4294967295.0, UID_MULTIEDIT);
        }
        if (i == 7) {
            PROP("items", "列表项", "数据", "新增、修改、排序和设置初始选中项。",
                 uidArray("[{\"id\":1,\"text\":\"Item 1\",\"enabled\":true,\"selected\":true},"
                          "{\"id\":2,\"text\":\"Item 2\",\"enabled\":true},"
                          "{\"id\":3,\"text\":\"Item 3\",\"enabled\":false}]"), 0, 0, UID_CUSTOM_EDITOR);
            p[n - 1].validate = list_items_valid;
            PROP("data.selected", "默认选中索引", "数据", "未设置逐项选中状态时使用。从 0 开始，-1 表示无选中项。",
                 uidNumber(-1), -1, UID_MAX_LIST_ROWS-1, UID_MULTIEDIT);
            p[n - 1].validate = integer_valid;
            PROP("value.scrollY", "初始滚动位置", "视口", "列表初始纵向滚动位置。也可在画布上滚动设置。",
                 uidNumber(0), 0, 262144, UID_MULTIEDIT);
            PROP("behavior.selectionMode", "选择模式", "行为", "设置单选、多选或范围选择。", uidNumber(0),0,2,UID_MULTIEDIT);
            static const uid_choice selection[]={{"单选",0},{"多选",1},{"范围选择",2}};
            p[n - 1].choices=selection;
            p[n - 1].choice_count=(int)(sizeof(selection)/sizeof(*selection));
            PROP("behavior.repeatSelect", "通知重复选择", "行为", "再次选择同一项时触发选中事件。", uidBool(0),0,1,UID_MULTIEDIT);
            PROP("behavior.scrollbarMode", "滚动条样式", "行为", "切换完整或紧凑的滚动条。", uidNumber(0),0,1,UID_MULTIEDIT);
            static const uid_choice scrollbar[]={{"完整",0},{"紧凑",1}};
            p[n - 1].choices=scrollbar;
            p[n - 1].choice_count=(int)(sizeof(scrollbar)/sizeof(*scrollbar));
#define METRIC(KEY,LABEL,STYLE,DEFAULT,MIN,MAX) PROP(KEY,LABEL,"尺寸",LABEL,uidNumber(DEFAULT),MIN,MAX,UID_MULTIEDIT);
#define COLOR(KEY,LABEL,STYLE,DEFAULT) PROP(KEY,LABEL,"外观",LABEL,uidColor(DEFAULT),0,4294967295.0,UID_MULTIEDIT);
            UID_LIST_METRICS(METRIC)
            UID_LIST_COLORS(COLOR)
            UID_LIST_SCROLL_COLORS(COLOR)
#undef COLOR
#undef METRIC
        }
        if (i == 8 || i == 11) {
            PROP("columns", "表格列", "Data", "编辑列名、类型、宽度和排列顺序。",
                 uidArray("[{\"id\":1,\"title\":\"名称\",\"width\":140,\"type\":0,\"resizable\":true},"
                          "{\"id\":2,\"title\":\"数值\",\"width\":110,\"type\":1,\"resizable\":true}]"),
                 0, 0, UID_CUSTOM_EDITOR);
            p[n - 1].validate = table_columns_valid;
            PROP("rows", "示例数据行", "Data", "在表格中直接编辑单元格及行顺序。",
                 uidArray("[]"), 0, 0, UID_CUSTOM_EDITOR);
            p[n - 1].validate = table_rows_valid;
            PROP("rowStyles", "行样式", "Data", "在示例表格中选择行，设置高度、状态和颜色。",
                 uidArray("[]"), 0, 0, UID_CUSTOM_EDITOR);
            p[n - 1].validate = table_styles_valid;
            PROP("cellStyles", "单元格样式", "Data", "在示例表格中选择单元格，设置提示、类型、状态和颜色。",
                 uidArray("[]"), 0, 0, UID_CUSTOM_EDITOR);
            p[n - 1].validate = table_styles_valid;
            p[n - 1].user = (void *)"cell";
            PROP("merges", "合并单元格", "Data", "在表格中选择矩形区域，合并、拆分或停用。",
                 uidArray("[]"), 0, 0, UID_CUSTOM_EDITOR);
            p[n - 1].validate = table_merges_valid;
            if (i == 8) {
                PROP("editorConfigs", "单元格编辑器", "Data", "按行、列或单元格配置数值、选项、日期和颜色编辑器。",
                     uidArray("[]"), 0, 0, UID_CUSTOM_EDITOR);
                p[n - 1].validate = table_editors_valid;
            }
            static const uid_choice tableSelection[] = {{"单元格",0},{"整行",1}};
            static const uid_choice tableScrollbar[] = {{"完整",0},{"紧凑",1}};
            static const uid_choice tableEdit[] = {{"显示",0},{"快速编辑",1},{"直接编辑",2}};
#define TABLE_NUMBER(KEY, LABEL, GROUP, DEFAULT, MIN, MAX) \
            PROP(KEY,LABEL,GROUP,LABEL,uidNumber(DEFAULT),MIN,MAX, \
                 UID_MULTIEDIT | (uidTableSelectionProperty(KEY) ? UID_CUSTOM_EDITOR : 0));
#define TABLE_MODE(KEY, LABEL, DEFAULT, LIST) \
            PROP(KEY,LABEL,"行为",LABEL,uidNumber(DEFAULT),0,2, \
                 UID_MULTIEDIT | (uidTableSelectionProperty(KEY) ? UID_CUSTOM_EDITOR : 0)); \
            p[n-1].choices=LIST; p[n-1].choice_count=(int)(sizeof(LIST)/sizeof(*(LIST)));
#define TABLE_COLOR(FIELD, KEY, LABEL, DEFAULT) \
            PROP(KEY,LABEL,"外观",LABEL,uidColor(DEFAULT),0,4294967295.0,UID_MULTIEDIT);
            UID_TABLE_MODE(TABLE_MODE)
            if (i == 8) { TABLE_MODE("behavior.editMode","编辑模式",1,tableEdit) }
            UID_TABLE_METRICS(TABLE_NUMBER)
            int placement = n;
            UID_TABLE_PLACEMENT(TABLE_NUMBER)
            p[placement].validate = integer_valid;
            p[placement+1].validate = integer_valid;
            UID_TABLE_BODY_COLORS(TABLE_COLOR)
            UID_TABLE_SCROLL_COLORS(TABLE_COLOR)
#undef TABLE_COLOR
#undef TABLE_MODE
#undef TABLE_NUMBER
        }
        if (i == 9) {
            PROP("windows", "停靠窗口", "Layout", "配置窗口的停靠区域、顺序与默认活动页。",
                 uidArray("[{\"id\":1,\"title\":\"文档\",\"region\":0,\"active\":true,\"closable\":false},"
                          "{\"id\":2,\"title\":\"工具\",\"region\":1,\"active\":true,\"closable\":true}]"),
                 0, 0, UID_CUSTOM_EDITOR);
            p[n - 1].validate = dock_windows_valid;
            PROP(UID_DOCK_LAYOUT_KEY,"停靠布局","布局","画布保存的停靠布局。",uidArray("[]"),0,0,UID_HIDDEN);
            PROP("data.regions","区域尺寸","布局","按区域设置比例或固定像素，并预览布局。",uidArray("[]"),0,0,UID_CUSTOM_EDITOR);
            p[n-1].validate=dock_regions_valid;
            PROP("data.menuTitles","菜单名称","文字","设置浮动、自动隐藏和关闭等命令的名称。",uidArray("[]"),0,0,UID_CUSTOM_EDITOR);
            p[n-1].validate=dock_text_valid;
            PROP("data.tooltips","按钮提示","文字","设置停靠操作按钮的悬停提示。",uidArray("[]"),0,0,UID_CUSTOM_EDITOR);
            p[n-1].validate=dock_text_valid;
            static const char *const labels[] = {"默认左侧占比 (%)","默认右侧占比 (%)","默认顶部占比 (%)","默认底部占比 (%)"};
            static const double ratios[]={22,24,24,24};
            for (int region = UID_DOCK_LEFT; region < UID_DOCK_REGIONS; ++region)
                PROP(uidDockRegionSizeProperty(region),labels[region-1],"布局","在区域尺寸使用默认设置时生效。",
                     uidNumber(ratios[region-1]),0,100,UID_MULTIEDIT);
#define METRIC(FIELD,KEY,LABEL,DEFAULT) PROP(KEY,LABEL,"尺寸",LABEL,uidNumber(DEFAULT),0,4096,UID_MULTIEDIT);
#define COLOR(FIELD,KEY,LABEL,STYLE,DEFAULT) PROP(KEY,LABEL,"外观",LABEL,uidColor(DEFAULT),0,4294967295.0,UID_MULTIEDIT);
            UID_DOCK_METRICS(METRIC)
            UID_DOCK_COLORS(COLOR)
#undef COLOR
#undef METRIC
        }
        if (i == 10) {
            static const uid_choice textAlignChoices[] = {{"左对齐",272},{"居中",273},{"右对齐",274}};
            static const uid_choice textWrapChoices[] = {{"不换行",0},{"按词换行",1},{"按字换行",2}};
            PROP("text", "文字", "文字", "链接显示文字。", uidString("Hyperlink"), 0, 0, UID_MULTIEDIT);
            PROP("fontSize", "字号", "文字", "字号由窗体字体提供。", uidNumber(18), 10, 96, UID_MULTIEDIT);
#define LINK_COLOR(FIELD, SETTER, KEY, LABEL, DEFAULT) PROP(KEY,LABEL,"外观",LABEL,uidColor(DEFAULT),0,4294967295.0,UID_MULTIEDIT);
#define LINK_CHOICE(FIELD, SETTER, KEY, LABEL, DEFAULT, CHOICES) \
            PROP(KEY,LABEL,"文字",LABEL,uidNumber(DEFAULT),0,INT32_MAX,UID_MULTIEDIT); \
            p[n-1].choices = CHOICES; p[n-1].choice_count = (int)(sizeof(CHOICES)/sizeof(*(CHOICES)));
#define LINK_BOOL(FIELD, KEY, LABEL) PROP(KEY,LABEL,"文字",LABEL,uidBool(1),0,1,UID_MULTIEDIT);
#define LINK_SPACING(FIELD, SETTER, KEY, LABEL) PROP(KEY,LABEL,"文字",LABEL,uidNumber(0),0,4096,UID_MULTIEDIT);
            UID_HYPERLINK_COLORS(LINK_COLOR)
            UID_HYPERLINK_FLAGS(LINK_CHOICE)
            UID_HYPERLINK_UNDERLINES(LINK_BOOL)
            UID_HYPERLINK_SPACING(LINK_SPACING)
#undef LINK_SPACING
#undef LINK_BOOL
#undef LINK_CHOICE
#undef LINK_COLOR
        }
        if (i == 12) {
            static const uid_choice scrollbar[] = {{"完整",0},{"紧凑",1}};
            PROP("nodes","树节点","数据","编辑节点层级、内容、初始展开和选中状态。",
                 uidArray("[{\"id\":1,\"parent\":-1,\"text\":\"Root\",\"expanded\":true,\"enabled\":true,\"icon\":true,\"checkbox\":false,\"checked\":false},"
                          "{\"id\":2,\"parent\":1,\"text\":\"Child\",\"expanded\":true,\"enabled\":true,\"icon\":true,\"checkbox\":true,\"checked\":false}]"),
                 0,0,UID_CUSTOM_EDITOR);
            p[n-1].validate = tree_items_valid;
            PROP("data.selected","初始选中节点","数据","从树中选择窗体打开时选中的节点。",uidNumber(1),-1,INT32_MAX,UID_CUSTOM_EDITOR);
            p[n-1].validate = integer_valid;
            PROP("value.scrollY","初始滚动位置","视口","初始垂直偏移。",uidNumber(0),0,262144,UID_MULTIEDIT);
            PROP("behavior.scrollbarMode","滚动条模式","行为","滚动条的显示形式。",uidNumber(0),0,1,UID_MULTIEDIT);
            p[n-1].choices = scrollbar;
            p[n-1].choice_count = sizeof(scrollbar)/sizeof(*scrollbar);
#define TREE_METRIC(KEY, LABEL, DEFAULT, MIN, MAX) PROP(KEY,LABEL,"尺寸",LABEL,uidNumber(DEFAULT),MIN,MAX,UID_MULTIEDIT);
#define TREE_COLOR(FIELD, KEY, LABEL, DEFAULT) PROP(KEY,LABEL,"外观",LABEL,uidColor(DEFAULT),0,4294967295.0,UID_MULTIEDIT);
            UID_TREE_METRICS(TREE_METRIC)
            UID_TREE_BODY_COLORS(TREE_COLOR)
            UID_TREE_DECORATION_COLORS(TREE_COLOR)
            UID_TABLE_SCROLL_COLORS(TREE_COLOR)
#undef TREE_COLOR
#undef TREE_METRIC
        }
        if (i==13 || i==14) {
            static const uid_choice placement[]={{"顶部",0},{"底部",1},{"左侧",2},{"右侧",3}};
            static const uid_choice modes[]={{"可展开多组",0},{"仅展开一组",1}};
            int tabs=i==13;
            int kind=tabs ? UID_SECTION_TABS : UID_SECTION_ACCORDION;
            const char *initial=tabs ?
                "[{\"id\":1,\"title\":\"Design\"},{\"id\":2,\"title\":\"Preview\"},{\"id\":3,\"title\":\"Code\",\"dirty\":true}]" :
                "[{\"id\":1,\"title\":\"General\",\"expanded\":true},{\"id\":2,\"title\":\"Appearance\"},{\"id\":3,\"title\":\"Layout\"}]";
            PROP(uidSectionProperty(kind),tabs ? "页面" : "分组","数据","编辑标题、顺序和各项初始状态。",
                 uidArray(initial),0,0,UID_CUSTOM_EDITOR);
            p[n-1].validate=sections_valid;
            p[n-1].user=(void *)(intptr_t)kind;
#define METRIC(KEY,LABEL,DEFAULT,MIN,MAX) PROP(KEY,LABEL,"尺寸",LABEL,uidNumber(DEFAULT),MIN,MAX,UID_MULTIEDIT);
#define COLOR(KEY,LABEL,DEFAULT) PROP(KEY,LABEL,"外观",LABEL,uidColor(DEFAULT),0,4294967295.0,UID_MULTIEDIT);
            if (tabs) {
                PROP("data.selected","初始页签","数据","从 0 开始的页面索引，-1 由控件自动选择第一个可用页签。",
                     uidNumber(0),-1,UID_MAX_TABS_PAGES-1,0);
                p[n-1].validate=integer_valid;
                PROP("value.scrollX","初始页签滚动","视口","页签栏的初始偏移。",uidNumber(0),0,131072,UID_MULTIEDIT);
                PROP("behavior.placement","页签位置","行为","页签栏所在的一侧。",uidNumber(0),0,3,UID_MULTIEDIT);
                p[n-1].choices=placement;
                p[n-1].choice_count=4;
                PROP("behavior.scrollable","允许滚动","行为","页签超出可见区域时允许滚动。",uidBool(1),0,1,UID_MULTIEDIT);
                PROP("behavior.closeButtons","显示关闭按钮","行为","在页签上显示关闭按钮。",uidBool(1),0,1,UID_MULTIEDIT);
                UID_TABS_METRICS(METRIC)
                UID_TABS_COLORS(COLOR)
                UID_TABS_FRAME_COLORS(COLOR)
            } else {
                PROP("behavior.mode","展开方式","行为","控制可以同时展开的分组数量。",uidNumber(0),0,1,UID_MULTIEDIT);
                p[n-1].choices=modes;
                p[n-1].choice_count=2;
                UID_ACCORDION_METRICS(METRIC)
                UID_ACCORDION_COLORS(COLOR)
            }
#undef COLOR
#undef METRIC
        }
        if (i==15) {
            PROP("text.title","标题","文字","显示在标题栏中的文字。",uidString("Window"),0,0,UID_MULTIEDIT);
            PROP("behavior.open","启动时打开","行为","运行时创建窗口后立即打开。",uidBool(1),0,1,UID_MULTIEDIT);
            PROP("behavior.collapsed","初始折叠","行为","打开后仅显示标题栏。",uidBool(0),0,1,UID_MULTIEDIT);
            PROP("behavior.maximized","初始最大化","行为","打开后按窗口的可用空间最大化。",uidBool(0),0,1,UID_MULTIEDIT);
#define FLAG(KEY,LABEL,DEFAULT,SETTER) PROP(KEY,LABEL,"行为",LABEL,uidBool(DEFAULT),0,1,UID_MULTIEDIT);
            UID_WINDOW_FLAGS(FLAG)
#undef FLAG
            PROP("behavior.resizeEdges","缩放边","行为","选择允许通过鼠标改变大小的窗口边。",uidNumber(15),0,15,UID_CUSTOM_EDITOR);
            p[n-1].validate=integer_valid;
            PROP("data.iconSource","标题图标","图标","选择图片并预览裁剪。",uidString(""),0,0,UID_CUSTOM_EDITOR);
#define CROP(KEY,LABEL,FIELD) PROP(KEY,LABEL,"图标","宽度或高度为 0 时使用整张图片。",uidNumber(0),0,32768,UID_MULTIEDIT);
#define METRIC(KEY,LABEL,STYLE,DEFAULT,MIN,MAX) PROP(KEY,LABEL,"尺寸",LABEL,uidNumber(DEFAULT),0,MAX,UID_MULTIEDIT);
#define COLOR(KEY,LABEL,STYLE,DEFAULT) PROP(KEY,LABEL,"外观",LABEL,uidColor(DEFAULT),0,4294967295.0,UID_MULTIEDIT);
            UID_WINDOW_ICON_CROP(CROP)
            UID_WINDOW_CHROME(METRIC)
            UID_WINDOW_ICON_SIZE(METRIC)
            UID_WINDOW_MINIMUM(METRIC)
            UID_WINDOW_COLORS(COLOR)
            UID_WINDOW_STATE_COLORS(COLOR)
#undef COLOR
#undef METRIC
#undef CROP
        }
#undef PROP
        int click = i == 4 || i == 10;
        int has_event = (i >= 3 && i <= 7) || i == 10 || i >= 12;
        event = (uid_event_desc){click   ? "click"
                                 : i == 7 ? "selectionChanged"
                                 : i == 3 ? "textChanged"
                                          : "checkedChanged",
                                 click   ? "Click"
                                 : i == 7 ? "Selection Changed"
                                 : i == 3 ? "Text Changed"
                                          : "Checked Changed",
                                 "Double-click the control to create or navigate to a handler.",
                                 click   ? 0
                                 : i == 7 ? UID_NUMBER
                                 : i == 3 ? UID_STRING
                                          : UID_BOOL,{0}};
        if (i == 6) event = (uid_event_desc){"dividerChanged","分隔条移动","传入移动的分隔条索引。",UID_NUMBER,{0}};
        if (i == 12) event = (uid_event_desc){"selectionChanged","节点选择变化","传入选中的节点 ID。",UID_NUMBER,{0}};
        if (i == 13) event = (uid_event_desc){"selectionChanged","页签选择变化","传入选中的页签索引。",UID_NUMBER,{0}};
        if (i == 14) event = (uid_event_desc){"sectionChanged","分组切换","传入交互分组的索引和分组 ID。",UID_NUMBER,{UID_NUMBER}};
        if (i == 15) event = (uid_event_desc){"close","窗口关闭","用户点击窗口的关闭按钮后触发。",0,{0}};
        const uid_event_desc *events=has_event ? &event : NULL;
        int eventCount=has_event;
        const char *defaultEvent=has_event ? event.id : "";
        if (i==8 || i==11) {
            events=tableEvents;
            eventCount=i==8 ? (int)(sizeof(tableEvents)/sizeof(*tableEvents)) : 3;
            defaultEvent=i==8 ? tableEvents[3].id : tableEvents[0].id;
        }
        d = (uid_control_desc){sizeof(d),
                               UID_API_VERSION,
                               types[i],
                               names[i],
                               prefix[i],
                               defaultEvent,
                               i <= 1 || i == 6 || i == 9 || i >= 13 ? UID_CONTAINER | (i == 0 ? UID_ROOT : 0) : 0,
                               p,
                               n,
                               events,
                               eventCount};
        r = register_builtin_control(c, &d);
        if (r)
            return r;
    }
    return register_scalar_controls(c);
}
