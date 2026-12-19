#include "allocation_failure.hpp"
#include "../native/jieba_binding.cpp"

static void compare(const Words &actual, const Words &expected)
{
    assert(actual.size() == expected.size());
    for (size_t i = 0; i < actual.size(); ++i) {
        assert(actual[i].word == expected[i].word);
        assert(actual[i].offset == expected[i].offset);
        assert(actual[i].unicode_offset == expected[i].unicode_offset);
        assert(actual[i].unicode_length == expected[i].unicode_length);
    }
}

static size_t insertion_failures()
{
    size_t failures = 0;
    for (size_t i = 1; i < 256; ++i) {
        auto *trie = xl_jieba_trie_create();
        assert(trie && xl_jieba_trie_insert(trie, "a", "A", 0.5, "letter") == 1);
        injected = false;
        fail_at = i;
        int result = xl_jieba_trie_insert(trie, "abc", "extended", -3.0, "tag");
        fail_at = 0;
        void *ptr;
        assert(xl_jieba_trie_lookup(trie, "a", &ptr) == 1 && ptr);
        assert(xl_jieba_trie_lookup(trie, "abc", &ptr) == 1);
        if (!injected) {
            assert(result == 1 && ptr);
            xl_jieba_trie_close(trie);
            break;
        }
        assert(result == -1 && !ptr && trie->entries.size() == 1);
        assert(xl_jieba_trie_insert(trie, "abc", "recovered", 0.0, "") == 1);
        xl_jieba_trie_close(trie);
        ++failures;
    }
    assert(failures > 4 && failures < 255);
    return failures;
}

static void verify_counted_keys()
{
    auto *trie = xl_jieba_trie_create();
    assert(trie);
    xstrview key{"prefix\0binary-name", 18}, value{"a\0b", 3}, tag{"x\0y", 3};
    assert(xl_jieba_trie_insert_view(trie, key, value, 0.5, tag) == 1);
    void *entry = nullptr;
    assert(xl_jieba_trie_lookup(trie, "prefix", &entry) == 1 && !entry);
    assert(xl_jieba_trie_lookup_view(trie, key, &entry) == 1 && entry);
    const auto alias = xl_jieba_trie_text_view(entry);
    const auto label = xl_jieba_entry_tag_view(entry);
    assert(alias.Size == 3 && !memcmp(alias.Data, value.Data, 3));
    assert(label.Size == 3 && !memcmp(label.Data, tag.Data, 3));
    assert(xl_jieba_trie_lookup_view(trie, {nullptr, 1}, &entry) == -1 && !entry);
    assert(!xl_jieba_trie_graph_view(trie, {nullptr, 1}, 12));
    // Inject failure when allocating the counted key on replacement.
    fail_at = 1;
    assert(xl_jieba_trie_insert_view(trie, key, tag, -4.0, value) == -1 && !fail_at);
    assert(xl_jieba_trie_lookup_view(trie, key, &entry) == 1 && entry);
    assert(xl_jieba_entry_weight(static_cast<cppjieba::DictUnit *>(entry)) == 0.5);
    assert(xl_jieba_trie_delete_view(trie, key) == 1);
    xl_jieba_trie_close(trie);
}

static size_t share_failures(Dictionary *dict, Model *model)
{
    size_t failures = 0;
    for (size_t i = 1; i < 256; ++i) {
        injected = false;
        fail_at = i;
        auto *candidate = xl_jieba_query_share(dict, model);
        fail_at = 0;
        if (!injected) {
            assert(candidate);
            xl_jieba_query_close(candidate);
            break;
        }
        assert(!candidate && model->use_count() == 1 && dict->trie.use_count() == 1);
        ++failures;
    }
    assert(failures > 4 && failures < 255);
    return failures;
}

int main(int argc, char **argv)
{
    assert(argc == 4);
    verify_counted_keys();
    const auto inserts = insertion_failures();
    auto *dict = xl_jieba_dict_open(argv[1], "", 1);
    auto *model = xl_jieba_model_open(argv[2]);
    assert(dict && model);
    auto shares = share_failures(dict, model);
    auto *hmm = xl_jieba_hmm_share(model);
    auto *query = xl_jieba_query_share(dict, model);
    auto *mixed = xl_jieba_mix_share(dict, model);
    assert(hmm && query && mixed);
    auto *address = model->get();
    assert(model->use_count() == 4 && dict->trie.use_count() == 3);
    fail_at = 1;
    assert(xl_jieba_model_load(model, argv[2]) == -1 && !fail_at);
    fail_at = 1;
    assert(xl_jieba_model_load_emissions(model, 0, "a:1") == -1 && !fail_at);
    fail_at = 1;
    assert(xl_jieba_model_set_emission(model, 0, 'a', 1.0) == -1 && !fail_at);
    assert(xl_jieba_model_emission(model, 0, 'a', -3.0) == -3.0);
    assert(xl_jieba_model_load(model, argv[3]) == -1);
    assert(xl_jieba_model_start(model, 0) == 0);
    assert(xl_jieba_model_load(model, argv[2]) == 1 && address == model->get());
    assert(address->emitProbVec[0] == &address->emitProbB && address->emitProbVec[3] == &address->emitProbS);
    assert(xl_jieba_dict_insert(dict, "abc123", 300, "mixed"));
    const std::string text = u8"甲乙abc123 5G3.14，甲乙";
    cppjieba::HMMModel baseline(argv[2]);
    cppjieba::DictTrie trie(argv[1]);
    assert(trie.InsertUserWord("abc123", 300, "mixed"));
    cppjieba::QuerySegment search(&trie, &baseline);
    cppjieba::MixSegment mix(&trie, &baseline);
    cppjieba::HMMSegment direct(&baseline);
    xl_jieba_dict_close(dict);
    xl_jieba_model_close(model);
    Words expected;
    const std::string binary = text + std::string("\0x\0", 3) + text;
    xstrview view{binary.data(), binary.size()};
    search.Cut(binary, expected, true);
    auto *counted = static_cast<Words *>(xl_jieba_query_cut_view(query, view, 1));
    assert(counted);
    compare(*counted, expected);
    xl_jieba_words_free(counted);
    assert(!xl_jieba_query_cut_view(query, {nullptr, 5}, 1));
    assert(!xl_jieba_query_cut_view(query, {binary.data(), size_t(UINT32_MAX) + 1}, 1));
    // Fail the output object and the counted std::string copy independently.
    for (size_t index = 1; index <= 2; ++index) {
        fail_at = index;
        assert(!xl_jieba_query_cut_view(query, view, 1) && !fail_at);
    }
    search.Cut(text, expected, true);
    auto *terms = xl_jieba_query_cut(query, text.c_str(), 1);
    xl_jieba_query_close(query);
    assert(terms);
    compare(*terms, expected);
    xl_jieba_words_free(terms);
    mix.Cut(text, expected, false);
    terms = xl_jieba_mix_cut(mixed, text.c_str(), 0);
    xl_jieba_mix_close(mixed);
    assert(terms);
    compare(*terms, expected);
    xl_jieba_words_free(terms);
    direct.Cut(text, expected);
    terms = xl_jieba_hmm_cut(hmm, text.c_str());
    xl_jieba_hmm_close(hmm);
    assert(terms);
    compare(*terms, expected);
    xl_jieba_words_free(terms);
    std::cout << "Jieba native comparison, " << inserts << " trie and " << shares << " sharing failures ok\n";
}
