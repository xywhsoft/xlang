/* One detached subtree per open collection. A completed child passes to
 * exactly one owner. In particular, mapping keys remain private until their
 * values arrive, so duplicate detection always sees complete complex keys. */
typedef struct BuildFrame {
    struct BuildFrame *previous;
    struct fy_node *collection, *key;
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
        fy_node_free(f->key);
        fy_node_free(f->collection);
        free(f);
    }
    fy_document_destroy(b->tree);
    xl_yaml_reader_close(b->source);
    free(b);
}

XL_YAML_API void *xl_yaml_build_open(unsigned flags)
{
    TreeBuild *b = calloc(1, sizeof(*b));
    if (!b) return NULL;
    b->source = new_reader(flags);
    if (b->source) {
        struct fy_parser *p = b->source->parser;
        struct fy_event *start = fy_parse_event_create(p, FYET_DOCUMENT_START, 0,
            (const struct fy_version *)NULL, (const struct fy_tag *const *)NULL);
        if (start) {
            b->tree = fy_document_create_from_event(p, start);
            fy_parser_event_free(p, start);
        }
    }
    if (b->tree) return b;
    xl_yaml_build_close(b);
    return NULL;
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
    if (!f || f->mapping != (mapping != 0) || f->key) return -2;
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
