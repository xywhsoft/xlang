/* Built against the pinned libfyaml 0.9.6 tree, never against an installed SDK.
 * Peek wires the unfinished root into the document while the builder stack
 * still owns it. Undo this before returning, including on a failed copy. */
#define HAVE_CONFIG_H 1
#include "fy-docbuilder.h"
#include "fy-parse.h"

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
