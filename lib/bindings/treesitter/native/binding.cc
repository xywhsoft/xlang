#include <tree_sitter/api.h>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>

#include "xl_treesitter.h"

extern "C" const TSLanguage *tree_sitter_c(void);
extern "C" const TSLanguage *tree_sitter_json(void);

namespace {
constexpr size_t max_source = 8 * 1024 * 1024;
constexpr size_t max_output = 16 * 1024 * 1024;
constexpr int invalid = -1, failed = -2, overflow = -3, predicate = -4;
using Tree = std::unique_ptr<TSTree, decltype(&ts_tree_delete)>;
using Ranges = std::unique_ptr<TSRange, decltype(&std::free)>;

bool boundary(const std::string &s, int i) {
    return i >= 0 && (size_t(i) == s.size() ||
                      (size_t(i) < s.size() && (s[i] & 0xc0) != 0x80));
}

TSPoint advance(TSPoint p, const char *data, size_t count) {
    for (size_t i = 0; i < count; ++i) {
        if (data[i] == '\n') {
            ++p.row;
            p.column = 0;
        } else {
            ++p.column;
        }
    }
    return p;
}
} // namespace

struct xl_ts_tree {
    std::unique_ptr<TSParser, decltype(&ts_parser_delete)> parser{ts_parser_new(), ts_parser_delete};
    Tree tree{nullptr, ts_tree_delete};
    Ranges changed{nullptr, std::free};
    uint32_t count = 0;
    std::string source;
    std::unique_ptr<TSQuery, decltype(&ts_query_delete)> query{nullptr, ts_query_delete};
    std::unique_ptr<TSQueryCursor, decltype(&ts_query_cursor_delete)> cursor{nullptr, ts_query_cursor_delete};
    size_t emitted = 0;

    // Node and capture data are consumed synchronously and copied to xlang values.
    TSNode node{};
    TSRange span{};
    int pattern = -1, match = -1;
    std::string name, text;

    int select(TSNode n, int pattern_id = -1, int match_id = -1,
               const char *capture = "", size_t length = 0) {
        if (ts_node_is_null(n)) return invalid;
        auto start = ts_node_start_byte(n);
        auto end = ts_node_end_byte(n);
        if (end < start || end > source.size()) return failed;
        if (emitted + (end - start) + length > max_output) return overflow;
        try {
            name.assign(capture, length);
            text.assign(source, start, end - start);
        } catch (...) { return failed; }
        node = n;
        span = {ts_node_start_point(n), ts_node_end_point(n), start, end};
        pattern = pattern_id;
        match = match_id;
        emitted += end - start + length;
        return 1;
    }
};

int xl_ts_open(int grammar, const char *source, xl_ts_tree **out) {
    *out = nullptr;
    const auto *language = grammar == 0 ? tree_sitter_c() : grammar == 12 ? tree_sitter_json() : nullptr;
    if (!language || !source || std::strlen(source) > max_source) return invalid;
    try {
        auto doc = std::make_unique<xl_ts_tree>();
        if (!doc->parser || !ts_parser_set_language(doc->parser.get(), language)) return failed;
        doc->source = source;
        doc->tree.reset(ts_parser_parse_string(doc->parser.get(), nullptr, source, doc->source.size()));
        if (!doc->tree) return failed;
        *out = doc.release();
        return 0;
    } catch (...) { return failed; }
}

void xl_ts_close(xl_ts_tree *doc) { delete doc; }
const char *xl_ts_source(xl_ts_tree *doc) { return doc->source.c_str(); }
int xl_ts_has_error(xl_ts_tree *doc) { return ts_node_has_error(ts_tree_root_node(doc->tree.get())); }

int xl_ts_edit(xl_ts_tree *doc, int start, int end, const char *replacement) {
    const auto &s = doc->source;
    if (!replacement || start > end || !boundary(s, start) || !boundary(s, end)) return invalid;
    size_t n = std::strlen(replacement);
    if (s.size() - (end - start) + n > max_source) return overflow;

    // Edit a shared copy. The published tree and text stay paired even if the parse fails.
    try {
        std::string next = s;
        next.replace(start, end - start, replacement, n);
        TSPoint begin = advance({}, s.data(), start);
        TSInputEdit edit{uint32_t(start), uint32_t(end), uint32_t(start + n), begin,
                         advance(begin, s.data() + start, end - start), advance(begin, replacement, n)};
        Tree old(ts_tree_copy(doc->tree.get()), ts_tree_delete);
        if (!old) return failed;
        ts_tree_edit(old.get(), &edit);
        Tree parsed(ts_parser_parse_string(doc->parser.get(), old.get(), next.data(), next.size()), ts_tree_delete);
        if (!parsed) {
            ts_parser_reset(doc->parser.get());
            return failed;
        }
        uint32_t count = 0;
        Ranges ranges(ts_tree_get_changed_ranges(old.get(), parsed.get(), &count), std::free);
        if (count && !ranges) return failed;
        xl_ts_finish(doc);
        doc->changed.swap(ranges);
        doc->count = count;
        doc->source.swap(next);
        doc->tree.swap(parsed);
        doc->node = {};
        return int(count);
    } catch (...) { return failed; }
}

void xl_ts_changed(xl_ts_tree *doc, int index) {
    if (index >= 0 && uint32_t(index) < doc->count) doc->span = doc->changed.get()[index];
}

int xl_ts_select(xl_ts_tree *doc, int start, int end, int named) {
    TSNode root = ts_tree_root_node(doc->tree.get());
    doc->emitted = 0;
    if (start == -1 && end == -1) return doc->select(root);
    if (start > end || !boundary(doc->source, start) || !boundary(doc->source, end)) return invalid;
    return doc->select(named ? ts_node_named_descendant_for_byte_range(root, start, end)
                             : ts_node_descendant_for_byte_range(root, start, end));
}

void xl_ts_finish(xl_ts_tree *doc) {
    doc->cursor.reset();
    doc->query.reset();
    doc->emitted = 0;
}

int xl_ts_query(xl_ts_tree *doc, const char *pattern, int *offset) {
    xl_ts_finish(doc);
    *offset = 0;
    if (!pattern || !*pattern || std::strlen(pattern) > 65536) return invalid;
    TSQueryError error{};
    uint32_t pos = 0;
    doc->query.reset(ts_query_new(ts_tree_language(doc->tree.get()), pattern,
                                  std::strlen(pattern), &pos, &error));
    *offset = int(pos);
    auto *query = doc->query.get();
    if (!query) return -10 - int(error);
    if (ts_query_pattern_count(query) == 0) return invalid;
    // libtree-sitter delegates predicate evaluation to the language binding.
    for (uint32_t i = 0; i < ts_query_pattern_count(query); ++i) {
        uint32_t count = 0;
        ts_query_predicates_for_pattern(query, i, &count);
        if (count != 0) return predicate;
    }
    doc->cursor.reset(ts_query_cursor_new());
    if (!doc->cursor) return failed;
    ts_query_cursor_set_match_limit(doc->cursor.get(), 4096);
    ts_query_cursor_exec(doc->cursor.get(), query, ts_tree_root_node(doc->tree.get()));
    return 0;
}

int xl_ts_next(xl_ts_tree *doc) {
    TSQueryMatch m{};
    uint32_t i = 0;
    auto *cursor = doc->cursor.get();
    if (!cursor) return invalid;
    bool ok = ts_query_cursor_next_capture(cursor, &m, &i);
    if (ts_query_cursor_did_exceed_match_limit(cursor)) return overflow;
    if (!ok) return 0;
    auto cap = m.captures[i];
    uint32_t len = 0;
    auto name = ts_query_capture_name_for_id(doc->query.get(), cap.index, &len);
    return doc->select(cap.node, m.pattern_index, m.id, name, len);
}

const char *xl_ts_kind(xl_ts_tree *doc) { return ts_node_type(doc->node); }
const char *xl_ts_capture(xl_ts_tree *doc) { return doc->name.c_str(); }
const char *xl_ts_text(xl_ts_tree *doc) { return doc->text.c_str(); }

int xl_ts_flags(xl_ts_tree *doc, int *pattern, int *match) {
    *pattern = doc->pattern;
    *match = doc->match;
    TSNode n = doc->node;
    return ts_node_is_named(n) | (ts_node_has_error(n) << 1) |
           (ts_node_is_error(n) << 2) | (ts_node_is_missing(n) << 3);
}

void xl_ts_span(xl_ts_tree *doc, int *start, int *end, int *row, int *column, int *last_row, int *last_column) {
    const auto &s = doc->span;
    *start = s.start_byte;
    *end = s.end_byte;
    *row = s.start_point.row;
    *column = s.start_point.column;
    *last_row = s.end_point.row;
    *last_column = s.end_point.column;
}
