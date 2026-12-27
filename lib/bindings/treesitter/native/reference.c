// Independent check: always parse the entire input, walk the tree without queries.
#include <tree_sitter/api.h>
#include <stdio.h>
#include <string.h>

const TSLanguage *tree_sitter_c(void);
const TSLanguage *tree_sitter_json(void);

int main(int argc, char **argv) {
    if (argc != 3) return 1;
    FILE *fp = fopen(argv[2], "rb");
    if (!fp) return 2;
    char source[65536];
    size_t length = fread(source, 1, sizeof(source), fp);
    if (ferror(fp) || !feof(fp)) return 3;
    fclose(fp);

    int json = strcmp(argv[1], "json") == 0;
    TSParser *parser = ts_parser_new();
    if (!ts_parser_set_language(parser, json ? tree_sitter_json() : tree_sitter_c())) return 4;
    TSTree *tree = ts_parser_parse_string(parser, NULL, source, (uint32_t)length);
    if (!tree) return 5;
    TSNode root = ts_tree_root_node(tree);
    puts(ts_node_has_error(root) ? "broken" : "ok");
    TSTreeCursor cursor = ts_tree_cursor_new(root);
    for (;;) {
        TSNode n = ts_tree_cursor_current_node(&cursor);
        if (strcmp(ts_node_type(n), json ? "number" : "identifier") == 0) {
            TSPoint p = ts_node_start_point(n), q = ts_node_end_point(n);
            uint32_t a = ts_node_start_byte(n), b = ts_node_end_byte(n);
            printf("%u %u %u %u %u %u ", a, b, p.row, p.column, q.row, q.column);
            fwrite(source + a, 1, b - a, stdout);
            putchar('\n');
        }
        if (ts_tree_cursor_goto_first_child(&cursor)) continue;
        while (!ts_tree_cursor_goto_next_sibling(&cursor)) {
            if (!ts_tree_cursor_goto_parent(&cursor)) goto done;
        }
    }
done:
    ts_tree_cursor_delete(&cursor);
    ts_tree_delete(tree);
    ts_parser_delete(parser);
    return 0;
}
