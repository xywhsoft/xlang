/* A fresh emitter per record isolates directives, anchors and the JSON input
 * mode. In 0.9.6 fy_emit_document resets the flags tracking prior output. */
typedef struct {
    XlYamlSink sink;
    unsigned flags, extra;
    char *buffer;
    size_t length, capacity;
} XlYamlTrees;

static int collect_record(int kind, const char *text, size_t size, void *context)
{
    (void)kind;
    XlYamlTrees *writer = context;
    if (size >= SIZE_MAX - writer->length || size > INT_MAX) return -1;
    size_t need = writer->length + size + 1;
    if (need > writer->capacity) {
        size_t next = writer->capacity ? writer->capacity : 256;
        while (next < need) next = next > SIZE_MAX / 2 ? need : next * 2;
        char *p = malloc(next);
        if (!p) return -1;
        if (writer->length) memcpy(p, writer->buffer, writer->length);
        free(writer->buffer);
        writer->buffer = p;
        writer->capacity = next;
    }
    if (size) memcpy(writer->buffer + writer->length, text, size);
    writer->length += size;
    writer->buffer[writer->length] = 0;
    return (int)size;
}

static bool tree_format(unsigned flags)
{
    switch (flags & FYECF_MODE(FYECF_MODE_MASK)) {
    case FYECF_MODE_ORIGINAL:
    case FYECF_MODE_BLOCK:
    case FYECF_MODE_FLOW:
    case FYECF_MODE_FLOW_ONELINE:
    case FYECF_MODE_DEJSON:
    case FYECF_MODE_PRETTY:
    case FYECF_MODE_MANUAL:
    case FYECF_MODE_FLOW_COMPACT:
        return !(flags & FYECF_EXTENDED_CFG);
    default:
        return false;
    }
}

/* Only the tag handles actually emitted with this fragment must agree.
 * Look up the originating definition before the source document can close. */
static bool matching_directive(struct fy_document_state *state, struct fy_node *node, unsigned flags)
{
    struct fy_token *token = fy_node_get_tag_token(node);
    if (!token || (flags & FYECF_STRIP_TAGS)) return true;
    const struct fy_tag *tag = fy_tag_token_tag(token);
    if (!tag || !tag->handle) return false;
    if (!*tag->handle) return true; /* verbatim !<...> */
    struct fy_token *definition = fy_document_tag_directive_lookup(fy_node_document(node), tag->handle);
    const struct fy_tag *source = fy_tag_directive_token_tag(definition);
    if (!source || !source->prefix) return false;
    void *cursor = NULL;
    const struct fy_tag *dest;
    while ((dest = fy_document_state_tag_directive_iterate(state, &cursor))) {
        if (!dest->handle || !dest->prefix) return false;
        if (strcmp(tag->handle, dest->handle)) continue;
        if (strcmp(source->prefix, dest->prefix)) return false;
        if (!(flags & FYECF_STRIP_DOC) &&
            (flags & FYECF_TAG_DIR(FYECF_TAG_DIR_MASK)) != FYECF_TAG_DIR_OFF) return true;
        return (!strcmp(tag->handle, "!") && !strcmp(dest->prefix, "!")) ||
               (!strcmp(tag->handle, "!!") && !strcmp(dest->prefix, "tag:yaml.org,2002:"));
    }
    return false;
}

/* Resolve one edge at a time without expanding a cycle. An exported child
 * must not refer to an anchor which will be left behind in its parent. */
static int check_tree_fragment(struct fy_node *root, unsigned flags, struct fy_document_state *state)
{
    struct fy_document_iterator *it = fy_document_iterator_create();
    if (!it) return -1;
    int rc = 0;
    fy_document_iterator_node_start(it, root);
    struct fy_node *node;
    while ((node = fy_document_iterator_node_next(it))) {
        if (state && !matching_directive(state, node, flags)) {
            rc = -4;
            break;
        }
        if (!fy_node_is_alias(node)) continue;
        struct fy_node *target = fy_node_dereference(node);
        while (target && target != root) target = fy_node_get_document_parent(target);
        if (!target || (flags & FYECF_STRIP_LABELS)) {
            rc = -3;
            break;
        }
    }
    if (fy_document_iterator_get_error(it)) rc = -1;
    fy_document_iterator_destroy(it);
    return rc;
}

static int emit_selected(struct fy_emitter *emitter, struct fy_document *doc,
                         struct fy_node *root, bool terminate)
{
    if (fy_emit_document_start(emitter, doc, root)) return -1;
    if (fy_emitter_get_document_state(emitter) != fy_document_get_document_state(doc) ||
        fy_emit_root_node(emitter, root)) return -1;
    return terminate ? fy_emit_explicit_document_end(emitter) : fy_emit_document_end(emitter);
}

XL_YAML_API void *xl_yaml_node_document_text(struct fy_node *root, unsigned flags)
{
    if (!root || !tree_format(flags) || check_tree_fragment(root, flags, NULL)) return NULL;
    struct fy_emitter *emitter = fy_emit_to_string(flags ? flags : FYECF_DEFAULT);
    if (!emitter) return NULL;
    size_t size;
    char *text = NULL;
    if (!emit_selected(emitter, fy_node_document(root), root, false))
        text = fy_emit_to_string_collect(emitter, &size);
    fy_emitter_destroy(emitter);
    return text;
}

XL_YAML_API void *xl_yaml_trees_open(unsigned flags)
{
    if (!tree_format(flags) || flags & (FYECF_STRIP_DOC | FYECF_NO_ENDING_NEWLINE |
            FYECF_DOC_START_MARK_OFF | FYECF_DOC_END_MARK_OFF)) return NULL;
    if (!flags) flags = FYECF_DEFAULT;
    XlYamlTrees *writer = calloc(1, sizeof(*writer));
    if (!writer) return NULL;
    /* ORIGINAL can switch off the YAML separators for JSON input. */
    if (!(flags & FYECF_MODE(FYECF_MODE_MASK))) flags |= FYECF_MODE_BLOCK;
    writer->flags = flags | FYECF_DOC_START_MARK_ON | FYECF_DOC_END_MARK_ON;
    writer->sink.output = collect_record;
    writer->sink.context = writer;
    return writer;
}

XL_YAML_API void *xl_yaml_trees_output(unsigned flags, unsigned extra, XlYamlOutput output,
                                       void *context, const XlYamlOwner *owner)
{
    if (!output || !valid_output(flags, extra)) return NULL;
    XlYamlTrees *writer = xl_yaml_trees_open(flags);
    if (!writer) return NULL;
    if (!hold_callback(&writer->sink.owner, owner)) {
        free(writer);
        return NULL;
    }
    writer->extra = extra;
    writer->sink.output = output;
    writer->sink.context = context;
    return writer;
}

XL_YAML_API int xl_yaml_trees_failed(void *handle)
{
    XlYamlTrees *writer = handle;
    return writer && writer->sink.failed;
}

XL_YAML_API int xl_yaml_trees_busy(void *handle)
{
    XlYamlTrees *writer = handle;
    return writer && writer->sink.busy;
}

XL_YAML_API void xl_yaml_trees_close(void *handle)
{
    XlYamlTrees *writer = handle;
    if (!writer || writer->sink.busy) return;
    writer->sink.busy = true;
    if (writer->sink.owner.Drop) writer->sink.owner.Drop(writer->sink.owner.reference.Data);
    free(writer->buffer);
    free(writer);
}

XL_YAML_API int xl_yaml_trees_write(void *handle, struct fy_document *doc, struct fy_node *root)
{
    XlYamlTrees *writer = handle;
    if (!writer || writer->sink.busy || writer->sink.failed || !doc ||
        (root ? fy_node_document(root) != doc : !fy_document_root(doc))) return -1;
    int status = check_tree_fragment(root ? root : fy_document_root(doc), writer->flags, NULL);
    if (status) return status;
    struct fy_emitter *emitter = create_output(&writer->sink, writer->flags, writer->extra);
    if (!emitter) return -1;
    int rc = root ? emit_selected(emitter, doc, root, true) : fy_emit_document(emitter, doc);
    fy_emitter_destroy(emitter);
    if (writer->sink.failed) return -2;
    if (rc) writer->sink.failed = true;
    return rc;
}

XL_YAML_API void *xl_yaml_trees_take(void *handle)
{
    XlYamlTrees *writer = handle;
    if (!writer || writer->sink.busy || writer->sink.failed || writer->sink.output != collect_record)
        return NULL;
    if (!writer->buffer && collect_record(0, "", 0, writer)) return NULL;
    char *result = writer->buffer;
    writer->buffer = NULL;
    writer->length = writer->capacity = 0;
    return result;
}
