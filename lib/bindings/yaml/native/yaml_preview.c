/* Built against the pinned libfyaml 0.9.6 tree, never against an installed SDK.
 * Peek wires the unfinished root into the document while the builder stack
 * still owns it. Undo this before returning, including on a failed copy. */
#define HAVE_CONFIG_H 1
#include "fy-docbuilder.h"
#include "fy-parse.h"
#include "yaml_binding.h"
#include "../include/yaml_tree_abi.h"

void *xl_yaml_copy_preview(struct fy_document *tree, void *bank);

void *xl_yaml_snapshot_builder(struct fy_document_builder *builder, void *bank)
{
    struct fy_document *tree = fy_document_builder_get_document(builder);
    if (!tree) return NULL;
    if (tree->root) return xl_yaml_copy_preview(tree, bank);
    /* A finished root has no active stack. Calling peek then would assert. */
    if (!builder->next) return NULL;
    struct fy_document *peek = fy_document_builder_peek_document(builder);
    void *result = peek && peek->root ? xl_yaml_copy_preview(peek, bank) : NULL;
    tree->root = NULL;
    return result;
}

/* Keep the parser's own reader for the entire parse, including diagnostics.
 * This mirrors the two 0.9.6 prefix modes without replacing that reader.
 * Read the byte offset before the parser tears down the input. */
struct fy_document *xl_yaml_parse_prefix(struct fy_parser *parser, int block, size_t *bytes)
{
    if (block) fy_parser_set_block_only_mode(parser, true);
    else fy_parser_set_flow_only_mode(parser, true);
    struct fy_document *doc = fy_parse_load_document(parser);
    if (doc && parser->reader->current_ptr && parser->reader->current_ptr_start)
        *bytes = fy_reader_current_input_pos(parser->reader);
    return doc;
}

/* libfyaml bounds neither the stack used to print a comment nor the
 * accepted UTF-8 prefix. Reject bad input before opening a new token. */
int yaml_valid_comment(const char *text, size_t size)
{
    if (!text || size > 4096) return 0;
    while (size) {
        int width;
        int c = fy_utf8_get(text, size, &width);
        if ((c < 32 && c != '\n' && c != '\t') || c == 127) return 0;
        text += width;
        size -= (size_t)width;
    }
    return 1;
}

/* A document copy can share its tokens. Also, 0.9.6 caches both the text
 * of a placement and the combined text. Build a fresh token and publish
 * it only after every comment has been attached successfully. */
static struct fy_token *copy_comment_target(struct fy_token *old)
{
    struct fy_token *token;
    switch (old->type) {
    case FYTT_SCALAR:
        token = fy_token_create(old->type, &old->handle, old->scalar.style);
        if (token) {
            token->scalar.style_start = old->scalar.style_start;
            token->scalar.style_end = old->scalar.style_end;
            token->scalar.is_null = old->scalar.is_null;
        }
        return token;
    case FYTT_ALIAS:
        /* Parsed and constructed aliases in 0.9.6 own no path expression.
         * Preserve the '*' mark separately from the anchor name's span. */
        token = fy_token_create(old->type, &old->handle, (struct fy_path_expr *)NULL);
        if (token) token->alias.style_start = old->alias.style_start;
        return token;
    case FYTT_BLOCK_MAPPING_START:
    case FYTT_BLOCK_SEQUENCE_START:
    case FYTT_FLOW_MAPPING_START:
    case FYTT_FLOW_SEQUENCE_START:
        return fy_token_create(old->type, &old->handle);
    default:
        return NULL;
    }
}

XL_YAML_API int xl_yaml_node_set_comment(struct fy_node *node, int placement,
                                         const char *text, size_t length)
{
    if (!node || (unsigned int)placement >= fycp_max || !yaml_valid_comment(text, length)) return -1;
    struct fy_token **slot;
    switch (node->type) {
    case FYNT_SCALAR: slot = &node->scalar; break;
    case FYNT_MAPPING: slot = &node->mapping_start; break;
    case FYNT_SEQUENCE: slot = &node->sequence_start; break;
    default: return -1;
    }
    struct fy_token *old = *slot;
    if (!old || (old->type == FYTT_ALIAS && old->alias.expr)) return -1;
    enum fy_comment_placement which = (enum fy_comment_placement)placement;
    if (!length && !fy_token_comment_handle(old, which, false)) return 0;
    struct fy_token *token = copy_comment_target(old);
    if (!token) return -2;

    /* Preserve other placements verbatim, including source references.
     * Never remove a non-head entry in the SDK's linked list in place. */
    for (struct fy_token_comment *item = old->token_comment; item; item = item->next) {
        if (item->placement == which) continue;
        struct fy_atom *copy = fy_token_comment_handle(token, item->placement, true);
        if (!copy) goto fail;
        *copy = item->handle;
        fy_input_ref(copy->fyi);
    }
    if (length && fy_token_set_comment(token, which, text, length)) goto fail;
    *slot = token;
    fy_token_unref(old);
    return 0;
fail:
    fy_token_unref(token);
    return -2;
}

/* A hash index cannot represent a particular occurrence of a repeated
 * key. Use the SDK's list lookup for edits that depend on pair identity. */
static void use_pair_order(struct fy_node *mapping)
{
    if (mapping->xl && (fy_document_get_cfg(fy_node_document(mapping))->flags & FYPCF_ALLOW_DUPLICATE_KEYS)) {
        fy_accel_cleanup(mapping->xl);
        free(mapping->xl);
        mapping->xl = NULL;
    }
}

/* 0.9.6 attaches the accepted key to a detached pair. If no value
 * arrives, freeing just the key would fail the attached-node check. */
void xl_yaml_discard_pair(struct fy_node_pair *pair)
{
    if (pair) fy_node_pair_detach_and_free(pair);
}

int xl_yaml_complete_pair(struct fy_node_pair *pair, struct fy_node *value)
{
    struct fy_node *mapping = pair->parent;
    use_pair_order(mapping);
    if (fy_node_pair_update_with_value(pair, value)) return -1;
    /* The event API sets attached, but not parent or key_root. Restore
     * the same navigation and emission invariants as mapping_append. */
    pair->key->parent = mapping;
    pair->key->key_root = true;
    value->parent = mapping;
    fy_node_mark_synthetic(mapping);
    return 0;
}

/* The public remove primitive detaches the pair without freeing it or
 * marking the mapping synthetic. Pair destruction and the synthetic bit
 * are internal APIs, so keep both beside the other pinned-tree adapter. */
XL_YAML_API int xl_yaml_mapping_remove_at(struct fy_node *mapping, int index)
{
    if (index < 0 || !fy_node_is_mapping(mapping)) return -1;
    struct fy_node_pair *pair = fy_node_mapping_get_by_index(mapping, index);
    if (!pair) return 0;

    use_pair_order(mapping);
    if (fy_node_mapping_remove(mapping, pair)) return -1;
    fy_node_mark_synthetic(mapping);
    int rc = fy_node_pair_free(pair);
    assert(rc == 0);
    (void)rc;
    return 1;
}
