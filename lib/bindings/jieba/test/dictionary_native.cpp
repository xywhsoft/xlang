#include <cassert>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <new>

// Fail one C++ allocation at a time. Keep the SDK's own C allocations separate.
static size_t fail_at;
static bool injected;

void *operator new(size_t n)
{
    if (fail_at && !--fail_at) {
        injected = true;
        throw std::bad_alloc();
    }
    if (void *p = std::malloc(n ? n : 1)) return p;
    throw std::bad_alloc();
}

void operator delete(void *p) noexcept { std::free(p); }
void operator delete(void *p, size_t) noexcept { std::free(p); }

#include "../native/jieba_binding.cpp"

int main(int argc, char **argv)
{
    assert(argc == 3);
    assert(!xl_jieba_dict_open(argv[1], "", -1));
    assert(!xl_jieba_dict_open(argv[2], "", 0));
    // Populate the upstream per-path base cache before testing instance allocation.
    auto *dict = xl_jieba_dict_open(argv[1], "", 1);
    assert(dict);
    const auto *trie = xl_jieba_dict_trie(dict);
    const char *items[] = {"ABC 100 short", "ABCD 200 long", "ABCX 300 sibling"};
    assert(xl_jieba_dict_load_words(dict, items, 3) == 1);
    assert(xl_jieba_dict_delete(dict, "ABCD", "") == 1);
    assert(xl_jieba_dict_find(dict, "ABC") && xl_jieba_dict_find(dict, "ABCX"));
    assert(!xl_jieba_dict_find(dict, "ABCD"));
    assert(xl_jieba_dict_load_set(dict, items, 3) == 1);
    const char *text = "ABCX";
    auto *graph = xl_jieba_graph(trie, text, 512);
    assert(graph);
    cppjieba::RuneStrArray runes;
    assert(cppjieba::DecodeUTF8RunesInString(text, runes));
    std::vector<cppjieba::Dag> reference;
    trie->Find(runes.begin(), runes.end(), reference);
    assert(xl_jieba_graph_size(graph) == reference.size());
    for (size_t i = 0; i < reference.size(); ++i) {
        unsigned scalar, offset, length;
        size_t edges;
        xl_jieba_graph_node(graph, i, &scalar, &offset, &length, &edges);
        assert(scalar == runes[i].rune && offset == i && length == 1);
        assert(edges == reference[i].nexts.size());
        for (size_t j = 0; j < edges; ++j) {
            size_t last;
            void *entry;
            xl_jieba_graph_edge(graph, i, j, &last, &entry);
            assert(last == reference[i].nexts[j].first && entry == reference[i].nexts[j].second);
            auto span = xl_jieba_graph_text(graph, text, i, last);
            assert(span.Data == text + i && span.Size == last - i + 1);
        }
    }
    xl_jieba_graph_close(graph);
    void *entry = dict;
    fail_at = 1;
    assert(xl_jieba_lookup(trie, text, &entry) == -1 && !entry && !fail_at);
    assert(xl_jieba_lookup(trie, "unknown", &entry) == 1 && !entry);
    for (size_t i = 1; i <= 3; ++i) {
        fail_at = i;
        assert(!xl_jieba_graph(trie, text, 512) && !fail_at);
    }
    fail_at = 1;
    assert(xl_jieba_dict_load_words(dict, items, 3) == -1 && !fail_at);
    assert(xl_jieba_dict_find(dict, "ABCX"));
    xl_jieba_dict_close(dict);

    size_t failures = 0;
    for (size_t i = 1; i < 512; ++i) {
        injected = false;
        fail_at = i;
        auto *candidate = xl_jieba_dict_open(argv[1], "", 1);
        fail_at = 0;
        if (!injected) {
            assert(candidate);
            xl_jieba_dict_close(candidate);
            break;
        }
        assert(!candidate);
        ++failures;
    }
    assert(failures > 10 && failures < 511);
    std::cout << "Jieba native graph, deletion and " << failures << " constructor failures ok\n";
}
