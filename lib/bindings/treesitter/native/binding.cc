#include <tree_sitter/api.h>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>

#include "xl_treesitter.h"
#include "predicates.hpp"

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
    std::vector<filters::Capture> accepted;
    size_t position = 0;
    size_t limit = 0;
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
    doc->accepted.clear();
    doc->position = 0;
    doc->emitted = 0;
}

int xl_ts_query(xl_ts_tree *doc, const char *pattern, int *offset) {
    return xl_ts_query_limit(doc, pattern, 100000, offset);
}

int xl_ts_query_limit(xl_ts_tree *doc, const char *pattern, int limit, int *offset) {
    if (!doc || !offset) return invalid;
    xl_ts_finish(doc);
    *offset = 0;
    if (limit < 1 || limit > 100000) return invalid;
    doc->limit = size_t(limit);
    if (!pattern || !*pattern || std::strlen(pattern) > 65536) return invalid;
    TSQueryError error{};
    uint32_t pos = 0;
    doc->query.reset(ts_query_new(ts_tree_language(doc->tree.get()), pattern,
                                  std::strlen(pattern), &pos, &error));
    *offset = int(pos);
    auto *query = doc->query.get();
    if (!query) return -10 - int(error);
    if (ts_query_pattern_count(query) == 0) return invalid;
    try {
        std::vector<filters::Pattern> patterns;
        if (!filters::compile(query, patterns)) return predicate;
        decltype(doc->cursor) cursor{ts_query_cursor_new(), ts_query_cursor_delete};
        if (!cursor) return failed;
        ts_query_cursor_set_match_limit(cursor.get(), 4096);
        ts_query_cursor_exec(cursor.get(), query, ts_tree_root_node(doc->tree.get()));
        if (patterns.empty()) {
            doc->cursor.swap(cursor);
            return 0;
        }

        // A later sibling can still reject an earlier capture. Evaluate whole
        // matches, then merge their captures back into document order.
        TSQueryMatch match{};
        std::vector<filters::Capture> accepted;
        size_t bytes = 0;
        while (ts_query_cursor_next_match(cursor.get(), &match)) {
            if (ts_query_cursor_did_exceed_match_limit(cursor.get())) return overflow;
            const auto &checks = patterns[match.pattern_index];
            if (!std::all_of(checks.begin(), checks.end(), [&](const auto &check) {
                    return check.matches(match, doc->source);
                })) continue;
            if (accepted.size() + match.capture_count > doc->limit) return overflow;
            for (uint32_t i = 0; i < match.capture_count; ++i) {
                auto cap = match.captures[i];
                auto start = ts_node_start_byte(cap.node);
                auto end = ts_node_end_byte(cap.node);
                if (end < start || end > doc->source.size()) return failed;
                uint32_t length = 0;
                ts_query_capture_name_for_id(query, cap.index, &length);
                bytes += end - start + length;
                if (bytes > max_output) return overflow;
                accepted.push_back({cap, start, match.pattern_index, match.id});
            }
        }
        if (ts_query_cursor_did_exceed_match_limit(cursor.get())) return overflow;
        std::stable_sort(accepted.begin(), accepted.end(), [](const auto &a, const auto &b) {
            return a.start != b.start ? a.start < b.start : a.pattern < b.pattern;
        });
        doc->accepted.swap(accepted);
        return 0;
    } catch (...) { return failed; }
}

int xl_ts_next(xl_ts_tree *doc) {
    if (!doc->query) return invalid;
    filters::Capture item{};
    if (auto *cursor = doc->cursor.get()) {
        TSQueryMatch m{};
        uint32_t i = 0;
        bool ok = ts_query_cursor_next_capture(cursor, &m, &i);
        if (ts_query_cursor_did_exceed_match_limit(cursor)) return overflow;
        if (!ok) return 0;
        if (doc->position >= doc->limit) return overflow;
        item = {m.captures[i], 0, m.pattern_index, m.id};
    } else {
        if (doc->position >= doc->accepted.size()) return 0;
        item = doc->accepted[doc->position];
    }
    ++doc->position;
    uint32_t len = 0;
    auto name = ts_query_capture_name_for_id(doc->query.get(), item.capture.index, &len);
    return doc->select(item.capture.node, item.pattern, item.match, name, len);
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
