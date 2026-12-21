/* One detached subtree per open collection. A completed child passes to
 * exactly one owner. In particular, mapping keys remain private until their
 * values arrive, so duplicate detection always sees complete complex keys. */
typedef struct BuildFrame {
    struct BuildFrame *previous;
    struct fy_node *collection, *key;
    struct fy_node_pair *accepted;
    bool mapping;
} BuildFrame;

typedef struct {
    XlYamlReader *source;
    struct fy_document *tree;
    BuildFrame *top;
} TreeBuild;

XL_YAML_API void xl_yaml_build_close(void *handle)
{
    TreeBuild *b = handle;
    if (!b) return;
    while (b->top) {
        BuildFrame *f = b->top;
        b->top = f->previous;
        xl_yaml_discard_pair(f->accepted);
        fy_node_free(f->key);
        fy_node_free(f->collection);
        free(f);
    }
    fy_document_destroy(b->tree);
    xl_yaml_reader_close(b->source);
    free(b);
}

/* The pinned static 0.9.6 parser creates tags from its current state, while
 * DOCUMENT_START returns a separate state. This internal helper installs a
 * copy of the latter without sharing parser layout with the binding. */
int fy_parser_set_default_document_state(struct fy_parser *, struct fy_document_state *);

static int build_directives(TreeBuild *b, const char *const *handles, const char *const *prefixes, int count)
{
    for (int i = 0; i < count; ++i) {
        const char *handle = handles[i], *prefix = prefixes[i];
        if (!handle || !*handle || !prefix || !*prefix || handle[0] != '!') return -1;
        size_t len = strlen(handle);
        if (handle[len - 1] != '!') return -1;
        for (size_t j = 1; j + 1 < len; ++j) {
            char c = handle[j];
            if (!(c >= 'A' && c <= 'Z') && !(c >= 'a' && c <= 'z') &&
                !(c >= '0' && c <= '9') && c != '-') return -1;
        }
        for (const unsigned char *p = (const unsigned char *)prefix; *p; ++p)
            if (*p <= 0x20 || *p == 0x7f) return -1;
        for (int j = 0; j < i; ++j)
            if (!strcmp(handle, handles[j])) return -1;
        // Replace a built-in handle before attaching any tags to nodes.
        if (fy_document_tag_directive_lookup(b->tree, handle) &&
            fy_document_tag_directive_remove(b->tree, handle)) return -1;
        if (fy_document_tag_directive_add(b->tree, handle, prefix)) return -1;
    }
    struct fy_parser *p = b->source->parser;
    // The setter does not propagate a failed state copy. It allocates the
    // replacement before releasing the previous state, so check the swap.
    uintptr_t old = (uintptr_t)fy_parser_get_document_state(p);
    if (fy_parser_set_default_document_state(p, fy_document_get_document_state(b->tree))) return -1;
    struct fy_document_state *active = fy_parser_get_document_state(p);
    return active && (uintptr_t)active != old ? 0 : -1;
}

XL_YAML_API void *xl_yaml_build_configured(unsigned flags, int major, int minor,
                                           const char *const *handles, const char *const *prefixes, int count)
{
    struct fy_version version = {major, minor};
    if (count < 0 || (count && (!handles || !prefixes)) ||
        (major && !fy_version_is_supported(&version))) return NULL;
    TreeBuild *b = calloc(1, sizeof(*b));
    if (!b) return NULL;
    b->source = new_reader(flags);
    if (b->source) {
        struct fy_parser *p = b->source->parser;
        struct fy_event *start = fy_parse_event_create(p, FYET_DOCUMENT_START, 0,
            major ? (const struct fy_version *)&version : NULL, (const struct fy_tag *const *)NULL);
        if (start) {
            b->tree = fy_document_create_from_event(p, start);
            fy_parser_event_free(p, start);
        }
    }
    if (b->tree && ((!count && !major) || !build_directives(b, handles, prefixes, count))) return b;
    xl_yaml_build_close(b);
    return NULL;
}

XL_YAML_API void *xl_yaml_build_open(unsigned flags)
{
    return xl_yaml_build_configured(flags, 0, 0, NULL, NULL, 0);
}

/* Optional admission step between a completed event key and its value.
 * Keep the original alternating-key API and its error timing unchanged. */
XL_YAML_API int xl_yaml_build_accept_key(void *handle)
{
    TreeBuild *b = handle;
    BuildFrame *f = b ? b->top : NULL;
    if (!f || !f->mapping || !f->key) return -2;
    if (!(fy_document_get_cfg(b->tree)->flags & FYPCF_ALLOW_DUPLICATE_KEYS) &&
        fy_node_mapping_lookup_pair(f->collection, f->key)) {
        fy_node_free(f->key);
        f->key = NULL;
        return 0;
    }
    f->accepted = fy_node_pair_create_with_key(b->tree, f->collection, f->key);
    if (!f->accepted) return -1;
    f->key = NULL;
    return 1;
}

static int build_attach(TreeBuild *b, struct fy_node *node)
{
    if (!node) return -1;
    BuildFrame *f = b->top;
    int rc;
    if (!f) {
        rc = fy_document_root(b->tree) ? -2 : fy_document_set_root(b->tree, node);
    } else if (!f->mapping) {
        rc = fy_node_sequence_add_item(f->collection, node);
    } else if (f->accepted) {
        rc = xl_yaml_complete_pair(f->accepted, node);
        if (!rc) f->accepted = NULL;
    } else if (!f->key) {
        f->key = node;
        return 0;
    } else {
        rc = fy_node_mapping_append(f->collection, f->key, node);
        if (!rc) f->key = NULL;
    }
    if (rc) fy_node_free(node);
    return rc;
}

static struct fy_node *build_node(TreeBuild *b, struct fy_event *event)
{
    if (!event) return NULL;
    struct fy_parser *p = b->source->parser;
    struct fy_node *node = fy_node_create_from_event(b->tree, p, event);
    fy_parser_event_free(p, event);
    return node;
}

XL_YAML_API int xl_yaml_build_begin(void *handle, int mapping, int style,
                                   const char *anchor, const char *tag)
{
    TreeBuild *b = handle;
    if (!b || !b->tree || style < FYNS_ANY || style > FYNS_BLOCK) return -1;
    if (!b->top && fy_document_root(b->tree)) return -2;
    BuildFrame *f = calloc(1, sizeof(*f));
    if (!f) return -1;
    // ANY omits the start token. The 0.9.6 node constructor needs one.
    enum fy_node_style explicit_style = style == FYNS_FLOW ? FYNS_FLOW : FYNS_BLOCK;
    f->mapping = mapping != 0;
    f->collection = build_node(b, fy_parse_event_create(b->source->parser,
        mapping ? FYET_MAPPING_START : FYET_SEQUENCE_START, explicit_style,
        anchor && *anchor ? anchor : NULL, tag && *tag ? tag : NULL));
    if (!f->collection) {
        free(f);
        return -1;
    }
    f->previous = b->top;
    b->top = f;
    return 0;
}

XL_YAML_API int xl_yaml_build_end(void *handle, int mapping)
{
    TreeBuild *b = handle;
    if (!b || !b->tree) return -1;
    BuildFrame *f = b->top;
    if (!f || f->mapping != (mapping != 0) || f->key || f->accepted) return -2;
    struct fy_parser *p = b->source->parser;
    struct fy_event *end = fy_parse_event_create(p, mapping ? FYET_MAPPING_END : FYET_SEQUENCE_END);
    if (!end) return -1;
    int rc = fy_node_update_from_event(f->collection, p, end);
    fy_parser_event_free(p, end);
    if (rc) return -1;
    b->top = f->previous;
    rc = build_attach(b, f->collection);
    free(f);
    return rc;
}

XL_YAML_API int xl_yaml_build_scalar(void *handle, int style, const char *data, size_t length,
                                    const char *anchor, const char *tag)
{
    TreeBuild *b = handle;
    if (!b || !b->tree || (!data && length) || length >= UINT32_MAX ||
        style < FYSS_ANY || style > FYSS_FOLDED) return -1;
    return build_attach(b, build_node(b, fy_parse_event_create(b->source->parser,
        FYET_SCALAR, (enum fy_scalar_style)style, data ? data : "", length,
        anchor && *anchor ? anchor : NULL, tag && *tag ? tag : NULL)));
}

XL_YAML_API int xl_yaml_build_alias(void *handle, const char *name)
{
    TreeBuild *b = handle;
    if (!b || !b->tree || !name || !*name) return -1;
    return build_attach(b, build_node(b, fy_parse_event_create(b->source->parser, FYET_ALIAS, name)));
}

XL_YAML_API void *xl_yaml_build_take(void *handle)
{
    TreeBuild *b = handle;
    if (!b || !b->tree || b->top || !fy_document_root(b->tree)) return NULL;
    struct fy_parser *p = b->source->parser;
    struct fy_event *end = fy_parse_event_create(p, FYET_DOCUMENT_END, 0);
    if (!end) return NULL;
    int rc = fy_document_update_from_event(b->tree, p, end);
    fy_parser_event_free(p, end);
    if (rc) return NULL;
    struct fy_document *tree = b->tree;
    b->tree = NULL;
    return xl_yaml_receive_tree(tree, NULL);
}
