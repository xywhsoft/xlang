#include "../include/yaml_compose_abi.h"

/* The SDK stores untyped cookies and never dereferences them. Allow only
 * signed 32-bit IDs, so a recycled component cannot keep an xlang object. */
XL_YAML_API int xl_yaml_path_root(const XlYamlPath *p)
{
    return (int)(intptr_t)fy_path_get_root_user_data(p->path);
}

XL_YAML_API void xl_yaml_path_set_root(const XlYamlPath *p, int data)
{
    fy_path_set_root_user_data(p->path, (void *)(intptr_t)data);
}

XL_YAML_API int xl_yaml_path_last(const XlYamlPath *p)
{
    return (int)(intptr_t)fy_path_get_last_user_data(p->path);
}

XL_YAML_API void xl_yaml_path_set_last(const XlYamlPath *p, int data)
{
    fy_path_set_last_user_data(p->path, (void *)(intptr_t)data);
}

XL_YAML_API int xl_yaml_path_parent(const XlYamlPath *p)
{
    return (int)(intptr_t)fy_path_get_parent_user_data(p->path);
}

XL_YAML_API void xl_yaml_path_set_parent(const XlYamlPath *p, int data)
{
    fy_path_set_parent_user_data(p->path, (void *)(intptr_t)data);
}

static struct fy_path_component *path_owner(const XlYamlPath *p)
{
    return fy_path_last_not_collection_root_component(p->path);
}

XL_YAML_API int xl_yaml_path_key(const XlYamlPath *p)
{
    return (int)(intptr_t)fy_path_component_get_mapping_key_user_data(path_owner(p));
}

XL_YAML_API void xl_yaml_path_set_key(const XlYamlPath *p, int data)
{
    fy_path_component_set_mapping_key_user_data(path_owner(p), (void *)(intptr_t)data);
}

XL_YAML_API int xl_yaml_path_owner(const XlYamlPath *p)
{
    struct fy_path_component *owner = path_owner(p);
    return (int)(intptr_t)(fy_path_component_is_sequence(owner)
        ? fy_path_component_get_sequence_user_data(owner) : fy_path_component_get_mapping_user_data(owner));
}

XL_YAML_API void xl_yaml_path_set_owner(const XlYamlPath *p, int data)
{
    struct fy_path_component *owner = path_owner(p);
    if (fy_path_component_is_sequence(owner))
        fy_path_component_set_sequence_user_data(owner, (void *)(intptr_t)data);
    else
        fy_path_component_set_mapping_user_data(owner, (void *)(intptr_t)data);
}

typedef struct XlYamlComposition {
    struct fy_composer *composer;
    XlYamlReader *reader;
    XlYamlVisit visit;
    void *context;
    int status;
    bool controlled;
    size_t skip_depth;
} XlYamlComposition;

static enum fy_composer_return compose_visit(struct fy_parser *parser, struct fy_event *event,
                                            struct fy_path *path, void *userdata)
{
    XlYamlComposition *state = userdata;
    /* FYET_NONE is used internally to unwind errors. A stop inside a
     * complex key may otherwise be ignored by an enclosing SDK builder. */
    if (event->type == FYET_NONE) return FYCR_OK_CONTINUE;
    if (state->status || state->reader->input_error || fy_parser_get_stream_error(parser))
        return FYCR_OK_STOP;

    /* libfyaml 0.9.6 declares SKIP codes but fy_composer_return_is_ok()
     * only accepts CONTINUE and STOP. Keep feeding the composer so it still
     * validates input and tracks aliases, complex keys and the next sibling.
     * Deliver the matching end to balance the caller's path stack. */
    bool opening = event->type == FYET_SEQUENCE_START || event->type == FYET_MAPPING_START;
    if (state->skip_depth) {
        if (opening) ++state->skip_depth;
        if (event->type == FYET_SEQUENCE_END || event->type == FYET_MAPPING_END)
            --state->skip_depth;
        if (state->skip_depth) return FYCR_OK_CONTINUE;
    }

    struct fy_path *outer = fy_path_parent(path);
    struct fy_path_component *owner = fy_path_last_not_collection_root_component(path);
    struct fy_token *key = fy_path_component_mapping_get_scalar_key(owner);
    struct fy_token *tag = fy_path_component_mapping_get_scalar_key_tag(owner);
    XlYamlPath view = {
        .path = path, .depth = fy_path_depth(path),
        .root = fy_path_in_root(path), .collection = fy_path_in_collection_root(path),
        .sequence = fy_path_in_sequence(path), .index = fy_path_component_sequence_get_index(owner),
        .mapping = fy_path_in_mapping(path), .key = fy_path_in_mapping_key(path),
        .value = fy_path_in_mapping_value(path),
        .complex = fy_path_component_mapping_get_complex_key(owner) != NULL
    };
    /* libfyaml 0.9.6 recycles components without zeroing the cookies. */
    if (opening) {
        struct fy_path_component *last = fy_path_last_component(path);
        fy_path_set_last_user_data(path, NULL);
        if (fy_path_component_is_mapping(last))
            fy_path_component_set_mapping_key_user_data(last, NULL);
    }
    if (view.key && (!view.collection || event->type == FYET_MAPPING_START ||
                     event->type == FYET_SEQUENCE_START))
        fy_path_component_set_mapping_key_user_data(owner, NULL);

    /* Path strings have no length in this ABI. Never report a truncated
     * path for a quoted key containing an escaped NUL. */
    if (view.key && key) {
        size_t size = 0;
        const char *name = fy_token_get_text(key, &size);
        if (!name || memchr(name, 0, size)) {
            state->reader->input_error = "YAML path key cannot be represented as a C string";
            return FYCR_OK_STOP;
        }
    }
    char *text = fy_path_get_text(path);
    char *parent = outer ? fy_path_get_text(outer) : NULL;
    bool has_component = view.index >= 0 || (view.value && (key || view.complex));
    char *component = has_component ? fy_path_component_get_text(owner) : NULL;
    view.text = text;
    view.component = component;
    view.parent = parent;
    if (!text || (outer && !parent) || (has_component && !component)) {
        state->status = -1;
    } else {
        int rc = state->visit(event, key, tag, &view, state->context);
        if (rc <= 0) state->status = rc < 0 ? -1 : 1;
        else if (state->controlled && rc != 1) {
            if (rc == 2 && opening) state->skip_depth = 1;
            else state->status = -1;
        }
    }
    free(component);
    free(parent);
    free(text);
    return state->status ? FYCR_OK_STOP : FYCR_OK_CONTINUE;
}

static struct fy_document_builder *compose_key(struct fy_composer *composer)
{
    XlYamlComposition *state = fy_composer_get_cfg_userdata(composer);
    struct fy_parser *parser = state->reader->parser;
    struct fy_document_builder_cfg cfg = {
        .parse_cfg = *fy_parser_get_cfg(parser), .diag = fy_diag_ref(fy_composer_get_diag(composer))
    };
    struct fy_document_builder *builder = fy_document_builder_create(&cfg);
    if (!builder) {
        fy_diag_unref(cfg.diag);
        return NULL;
    }
    if (fy_document_builder_set_in_document(builder, fy_parser_get_document_state(parser), true)) {
        fy_document_builder_destroy(builder);
        return NULL;
    }
    return builder;
}

static enum fy_composer_return compose_event(struct fy_composer *composer, struct fy_path *path,
                                            struct fy_event *event)
{
    XlYamlComposition *state = fy_composer_get_cfg(composer)->userdata;
    if (event->type == FYET_NONE) return FYCR_OK_CONTINUE;
    struct fy_path *parent = fy_path_parent(path);
    if (fy_composer_get_path(composer) != path ||
        (parent ? fy_composer_get_next_path(composer, parent) : fy_composer_get_root_path(composer)) != path)
        return FYCR_ERROR;
    return compose_visit(state->reader->parser, event, path, state);
}

static int compose_open(XlYamlComposition *state)
{
    static const struct fy_composer_ops ops = {
        .process_event = compose_event, .create_document_builder = compose_key
    };
    XlYamlReader *reader = state->reader;
    struct fy_composer_cfg cfg = {
        .ops = &ops, .userdata = state, .diag = fy_parser_get_diag(reader->parser)
    };
    struct fy_composer *composer = fy_composer_create(&cfg);
    if (!composer) {
        fy_diag_unref(cfg.diag);
        return -1;
    }
    state->composer = composer;
    return 0;
}

static void discard_composition(XlYamlReader *reader)
{
    XlYamlComposition *state = reader->composition;
    if (!state) return;
    reader->composition = NULL;
    if (state->composer) fy_composer_destroy(state->composer);
    free(state);
}

/* Zero budget is reserved for the original one-shot reader. Charge every
 * parser event, including events whose callbacks are suppressed. */
static int compose_events(XlYamlComposition *state, int budget)
{
    XlYamlReader *reader = state->reader;
    for (;;) {
        struct fy_event *event = fy_parser_parse(reader->parser);
        if (!event) return 0;
        bool last = event->type == FYET_STREAM_END;
        enum fy_composer_return rc = reader->input_error ? FYCR_ERROR :
            fy_composer_process_event(state->composer, event);
        fy_parser_event_free(reader->parser, event);
        if (!fy_composer_return_is_ok(rc)) return -1;
        if (rc != FYCR_OK_CONTINUE || state->status || last) return 0;
        if (budget && !--budget) return 2;
    }
}

static int compose_stream(XlYamlComposition *state)
{
    if (compose_open(state)) return -1;
    int result = compose_events(state, 0);
    fy_composer_destroy(state->composer);
    return result;
}

XL_YAML_API int xl_yaml_compose_batch(void *handle, int budget, XlYamlVisit visit, void *context)
{
    XlYamlReader *reader = handle;
    if (!reader || !visit || budget < 1 || reader->busy || reader->cursor || reader->builder ||
        reader->event || reader->token || xl_yaml_reader_failed(reader)) return -1;
    // Resolved aliases require the SDK to build and replay a whole document.
    if (fy_parser_get_cfg(reader->parser)->flags & FYPCF_RESOLVE_DOCUMENT) return -2;
    reader->busy = true;
    XlYamlComposition *state = reader->composition;
    if (!state) {
        state = calloc(1, sizeof(*state));
        if (!state) {
            reader->busy = false;
            return -1;
        }
        reader->composition = state;
        state->reader = reader;
        state->controlled = true;
        if (compose_open(state)) {
            discard_composition(reader);
            reader->busy = false;
            return -1;
        }
    }

    // The composer keeps path state across calls, never a borrowed closure.
    state->visit = visit;
    state->context = context;
    int rc = compose_events(state, budget);
    state->visit = NULL;
    state->context = NULL;
    if (xl_yaml_reader_failed(reader) || rc < 0 || fy_diag_got_error(reader->diag)) rc = -1;
    else if (rc != 2) rc = state->skip_depth ? -1 : state->status;
    if (rc != 2) discard_composition(reader);
    reader->busy = false;
    return rc;
}

static int compose_reader(void *handle, XlYamlVisit visit, void *context, bool controlled)
{
    XlYamlReader *reader = handle;
    if (!reader || !visit || reader->busy || reader->composition || reader->cursor || reader->builder ||
        reader->event || reader->token || xl_yaml_reader_failed(reader)) return -1;
    XlYamlComposition state = {.reader = reader, .visit = visit, .context = context, .controlled = controlled};
    reader->busy = true;
    /* Resolution is defined by the SDK's document-load and replay branch.
     * Raw streaming drives the composer directly so stopping midway through
     * a document does not require detaching it from a non-idle parser. */
    int rc = fy_parser_get_cfg(reader->parser)->flags & FYPCF_RESOLVE_DOCUMENT
        ? fy_parse_compose(reader->parser, compose_visit, &state) : compose_stream(&state);
    reader->busy = false;
    if (xl_yaml_reader_failed(reader) || rc < 0 || fy_diag_got_error(reader->diag)) return -1;
    return state.skip_depth ? -1 : state.status;
}

XL_YAML_API int xl_yaml_compose(void *handle, XlYamlVisit visit, void *context)
{
    return compose_reader(handle, visit, context, false);
}

XL_YAML_API int xl_yaml_compose_controlled(void *handle, XlYamlVisit visit, void *context)
{
    return compose_reader(handle, visit, context, true);
}
