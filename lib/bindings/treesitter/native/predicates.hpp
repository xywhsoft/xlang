#pragma once

#include <tree_sitter/api.h>
#include <algorithm>
#include <string_view>
#include <vector>

namespace filters {

// String views borrow the query's string table until collection finishes.
inline std::string_view literal(const TSQuery *query, uint32_t id) {
    uint32_t length = 0;
    auto *bytes = ts_query_string_value_for_id(query, id, &length);
    return {bytes ? bytes : "", length};
}

struct Predicate {
    uint32_t left = 0;
    uint32_t right = 0;
    bool compare_captures = false;
    bool positive = true;
    bool any = false;
    std::vector<std::string_view> allowed;

    bool parse(const TSQuery *query, const TSQueryPredicateStep *args, size_t count) {
        if (count < 3 || args[0].type != TSQueryPredicateStepTypeString ||
            args[1].type != TSQueryPredicateStepTypeCapture) return false;
        auto name = literal(query, args[0].value_id);
        left = args[1].value_id;
        if (name == "any-of?" || name == "not-any-of?") {
            positive = name == "any-of?";
        } else {
            if (count != 3) return false;
            if (name == "not-eq?") positive = false;
            else if (name == "any-eq?") any = true;
            else if (name == "any-not-eq?") { any = true; positive = false; }
            else if (name != "eq?") return false;
            if (args[2].type == TSQueryPredicateStepTypeCapture) {
                compare_captures = true;
                right = args[2].value_id;
                return true;
            }
        }
        for (size_t i = 2; i < count; ++i) {
            if (args[i].type != TSQueryPredicateStepTypeString) return false;
            allowed.push_back(literal(query, args[i].value_id));
        }
        std::sort(allowed.begin(), allowed.end());
        return true;
    }

    bool matches(const TSQueryMatch &match, std::string_view source) const {
        // Walk repeated captures in occurrence order without allocating source copies.
        auto next = [&](uint32_t id, size_t &index, std::string_view &value) {
            while (index < match.capture_count) {
                auto cap = match.captures[index++];
                if (cap.index != id) continue;
                auto start = ts_node_start_byte(cap.node);
                value = source.substr(start, ts_node_end_byte(cap.node) - start);
                return true;
            }
            return false;
        };
        size_t i = 0, j = 0;
        std::string_view a, b;
        while (next(left, i, a)) {
            bool equal;
            if (compare_captures) {
                if (!next(right, j, b)) return false;
                equal = a == b;
            } else {
                equal = std::binary_search(allowed.begin(), allowed.end(), a);
            }
            bool accepted = equal == positive;
            if (any && accepted) return true;
            if (!any && !accepted) return false;
        }
        return !any && (!compare_captures || !next(right, j, b));
    }
};

using Pattern = std::vector<Predicate>;

inline bool compile(const TSQuery *query, std::vector<Pattern> &patterns) {
    auto count = ts_query_pattern_count(query);
    for (uint32_t i = 0; i < count; ++i) {
        uint32_t length = 0;
        auto *steps = ts_query_predicates_for_pattern(query, i, &length);
        if (!length) continue;
        if (patterns.empty()) patterns.resize(count);
        uint32_t begin = 0;
        for (uint32_t j = 0; j < length; ++j) {
            if (steps[j].type != TSQueryPredicateStepTypeDone) continue;
            patterns[i].emplace_back();
            auto &filter = patterns[i].back();
            if (!filter.parse(query, steps + begin, j - begin)) return false;
            auto declared = [&](uint32_t id) {
                return ts_query_capture_quantifier_for_id(query, i, id) != TSQuantifierZero;
            };
            if (!declared(filter.left) || (filter.compare_captures && !declared(filter.right))) return false;
            begin = j + 1;
        }
        if (begin != length) return false;
    }
    return true;
}

struct Capture {
    TSQueryCapture capture;
    uint32_t start;
    uint32_t pattern;
    uint32_t match;
};

} // namespace filters
