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

/* The public remove primitive detaches the pair without freeing it or
 * marking the mapping synthetic. Pair destruction and the synthetic bit
 * are internal APIs, so keep both beside the other pinned-tree adapter. */
XL_YAML_API int xl_yaml_mapping_remove_at(struct fy_node *mapping, int index)
{
    if (index < 0 || !fy_node_is_mapping(mapping)) return -1;
    struct fy_node_pair *pair = fy_node_mapping_get_by_index(mapping, index);
    if (!pair) return 0;

    /* A hash entry cannot distinguish two identical keys. The SDK tests
     * membership through the accelerator when present. A duplicate-aware
     * mapping needs list identity instead, including on subsequent lookups. */
    if (mapping->xl && (fy_document_get_cfg(fy_node_document(mapping))->flags & FYPCF_ALLOW_DUPLICATE_KEYS)) {
        fy_accel_cleanup(mapping->xl);
        free(mapping->xl);
        mapping->xl = NULL;
    }
    if (fy_node_mapping_remove(mapping, pair)) return -1;
    fy_node_mark_synthetic(mapping);
    int rc = fy_node_pair_free(pair);
    assert(rc == 0);
    (void)rc;
    return 1;
}
