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

// Compare counted output against the SDK, then fail each allocation in turn.
template<class Record, class Format>
static size_t compare_record(const Record &record, Format format)
{
    std::ostringstream stream;
    stream.imbue(std::locale::classic());
    stream << record;
    const auto expected = stream.str();
    for (size_t i = 1; i < 128; ++i) {
        injected = false;
        fail_at = i;
        auto *actual = static_cast<std::string *>(format());
        fail_at = 0;
        if (injected) {
            assert(!actual);
            continue;
        }
        assert(actual && *actual == expected && i > 1);
        xl_jieba_string_free(actual);
        return i - 1;
    }
    std::abort();
}

// Resetting five independent filters must either publish every new
// separator or leave the previous boundaries and all token offsets intact.
template<class Reset, class Inspect>
static size_t separator_failures(Reset reset, Inspect inspect)
{
    assert(reset(u8"晶.") == 1);
    const auto expected = inspect();
    assert(reset("..") == 0);
    for (size_t step = 1; step < 512; ++step) {
        size_t before = live_blocks;
        injected = false;
        fail_at = step;
        int code = reset("abcdefghijklmno");
        fail_at = 0;
        if (!injected) {
            assert(code == 1 && step > 1);
            const auto changed = inspect();
            for (size_t i = 0; i < expected.size(); ++i)
                assert(changed[i].size() != expected[i].size());
            return step - 1;
        }
        assert(code == -1 && live_blocks == before);
        const auto actual = inspect();
        for (size_t i = 0; i < expected.size(); ++i) compare(actual[i], expected[i]);
    }
    std::abort();
}

static void test_separator_rollback(const char *dictionary, const char *model)
{
    auto *hmm = xl_jieba_hmm_open(model);
    assert(hmm);
    auto single = separator_failures([&](const char *s) { return xl_jieba_hmm_reset(hmm, s); }, [&] {
        std::vector<Words> result(1);
        hmm->engine->Cut("A17.32", result[0]);
        return result;
    });
    xl_jieba_hmm_close(hmm);
    const std::string path(dictionary);
    const auto idf = path.substr(0, path.find_last_of("/\\") + 1) + "idf-numbers.idf";
    auto *all = xl_jieba_open_files(dictionary, model, dictionary, idf.c_str(), dictionary);
    assert(all);
    assert(xl_jieba_insert(all, u8"甲晶乙", 50000, "route"));
    auto combined = separator_failures([&](const char *s) { return xl_jieba_reset_separators(all, s); }, [&] {
        std::vector<Words> result(5);
        const std::string text = u8"甲晶乙";
        (*all)->CutSmall(text, result[0], 16);
        (*all)->CutHMM("A17.32", result[1]);
        (*all)->Cut(text, result[2], false);
        (*all)->CutAll(text, result[3]);
        (*all)->CutForSearch(text, result[4], false);
        return result;
    });
    xl_jieba_close(all);
    std::cout << "Jieba separator rollback " << single << " single " << combined << " combined ok\n";
}

static size_t verify_records()
{
    const std::string text = std::string("a\0b", 3) + std::string(1024, 'x');
    const xstrview view{text.data(), text.size()};
    size_t failures = compare_record(cppjieba::Word(text, UINT32_MAX, 0, 0),
        [&] { return xl_jieba_debug_word(view, UINT32_MAX); });
    failures += compare_record(cppjieba::RuneStr(0x1f603, 2, 4),
        [] { return xl_jieba_debug_rune(0x1f603, 2, 4); });
    cppjieba::KeywordExtractor::Word kw;
    kw.word = text;
    kw.weight = 1.23456789;
    kw.offsets = {0, 12, size_t(UINT32_MAX) + 1};
    failures += compare_record(kw, [&] {
        return xl_jieba_debug_keyword(view, kw.weight, 0, kw.offsets.data(), 3);
    });
    cppjieba::TextRankExtractor::Word ranked;
    ranked.word = text;
    ranked.weight = 0.00001234567;
    failures += compare_record(ranked, [&] {
        return xl_jieba_debug_keyword(view, ranked.weight, 1, nullptr, 0);
    });
    assert(!xl_jieba_debug_keyword(view, 0, 0, nullptr, 1));
    assert(!xl_jieba_debug_keyword(view, 0, 0, nullptr, -1));
    assert(!xl_jieba_debug_word({nullptr, 1}, 0));
    return failures;
}

static void verify_runes_and_ranges()
{
    void *output = &fail_at;
    int valid = 42;
    const unsigned char incomplete[] = {0x41, 0xf0, 0x9f};
    xl_jieba_decode_runes({incomplete, sizeof(incomplete)}, &output, &valid);
    assert(!valid && !output);
    xl_jieba_decode_runes({nullptr, 3}, &output, &valid);
    assert(valid == -1 && !output);
    const unsigned char strange[] = {0xc0, 0x80, 0x80, 0x41, 0xed, 0xa0, 0x80};
    cppjieba::Unicode expected;
    assert(cppjieba::DecodeUTF8RunesInString(reinterpret_cast<const char *>(strange), sizeof(strange), expected));
    fail_at = 1;
    xl_jieba_decode_runes({strange, sizeof(strange)}, &output, &valid);
    assert(!fail_at && valid == -1 && !output);
    xl_jieba_decode_runes({strange, sizeof(strange)}, &output, &valid);
    assert(valid == 1 && output && static_cast<RuneText *>(output)->runes.size() == expected.size());
    for (size_t i = 0; i < expected.size(); ++i) {
        unsigned int scalar = 0, offset = 0, length = 0;
        xl_jieba_rune_info(output, i, &scalar, &offset, &length);
        assert(expected[i] == scalar);
    }
    xl_jieba_runes_close(static_cast<RuneText *>(output));

    assert(!xl_jieba_runes_open({nullptr, 1}));
    auto *text = static_cast<RuneText *>(xl_jieba_runes_open({"a\0bc", 4}));
    assert(text);
    uint32_t bounds[] = {2, 4, 0, 3, 2, 4};
    assert(!xl_jieba_words_in_ranges(text, nullptr, 2));
    assert(!xl_jieba_words_in_ranges(text, bounds, 3));
    uint32_t invalid[] = {2, 4, 1, 5};
    assert(!xl_jieba_words_in_ranges(text, invalid, 4));
    invalid[3] = 1;
    assert(!xl_jieba_words_in_ranges(text, invalid, 4));
    for (size_t i = 1; i <= 3; ++i) {
        fail_at = i;
        assert(!xl_jieba_words_in_ranges(text, bounds, 6) && !fail_at);
    }
    auto first = text->runes.begin();
    std::vector<cppjieba::WordRange> ranges{{first + 2, first + 3}, {first, first + 2}, {first + 2, first + 3}};
    Words direct;
    cppjieba::GetWordsFromWordRanges(text->text, ranges, direct);
    auto *words = static_cast<Words *>(xl_jieba_words_in_ranges(text, bounds, 6));
    xl_jieba_runes_close(text);
    assert(words);
    compare(*words, direct);
    xl_jieba_words_free(words);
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

// Both kinds of owner must pin exactly the trie returned by the SDK.
// Failed retention or construction must not leave a hidden reference.
static void check_dictionary_views(const char *path, Dictionary *dict, Model *model)
{
    auto *files = xl_jieba_mp_open(path, "");
    assert(files);
    const auto *raw = xl_jieba_mp_trie(files);
    injected = false;
    fail_at = 1;
    auto *failed = xl_jieba_view_mp(files);
    fail_at = 0;
    assert(injected && !failed && files->engine.use_count() == 1);
    auto *view = xl_jieba_view_mp(files);
    assert(view && xl_jieba_view_trie(view) == raw);
    std::weak_ptr<const cppjieba::DictTrie> lifetime = *view;
    xl_jieba_mp_close(files);
    assert(!lifetime.expired());
    size_t attempts = 0;
    for (size_t i = 1; i < 256; ++i) {
        injected = false;
        fail_at = i;
        auto *reader = xl_jieba_mix_from_view(view, model);
        fail_at = 0;
        if (!injected) {
            assert(reader && xl_jieba_mix_trie(reader) == raw);
            auto *again = xl_jieba_view_mix(reader);
            assert(again && again->get() == raw);
            xl_jieba_view_close(view);
            xl_jieba_mix_close(reader);
            assert(lifetime.use_count() == 1 && again->get() == raw);
            xl_jieba_view_close(again);
            break;
        }
        ++attempts;
        assert(!reader && model->use_count() == 1 && lifetime.use_count() == 1);
    }
    assert(attempts > 1 && lifetime.expired());

    auto *borrowed = xl_jieba_mp_share(dict);
    assert(borrowed);
    auto *alias = xl_jieba_view_mp(borrowed);
    assert(alias && alias->get() == dict->trie.get());
    xl_jieba_mp_close(borrowed);
    assert(dict->trie.use_count() == 2 && alias->get() == dict->trie.get());
    xl_jieba_view_close(alias);
    assert(dict->trie.use_count() == 1);
    std::cout << "Dictionary view retention ok, constructor faults " << attempts << std::endl;
}

static xbytesview input_bytes(const std::string &text)
{
    return {reinterpret_cast<const unsigned char *>(text.data()), text.size()};
}

static void check_input_positions(Model *model)
{
    // The unbounded path shares getline with normal streams. An allocation
    // failure during a feed must not combine the prefix and a later block.
    const std::string lost(4096, 'x');
    auto *stream = xl_jieba_input_buffer({}, 1);
    assert(stream && xl_jieba_input_next(stream, nullptr, 1) == 0);
    assert(xl_jieba_input_feed(stream, XRT_BYTES_LITERAL("head"), 0));
    injected = false;
    fail_at = 1;
    assert(!xl_jieba_input_feed(stream, input_bytes(lost), 0) && injected);
    fail_at = 0;
    assert(!xl_jieba_input_feed(stream, XRT_BYTES_LITERAL("tail\n"), 0));
    assert(xl_jieba_input_next(stream, nullptr, 1) == -1);
    assert(xl_jieba_input_line_number(stream) == 0);
    xl_jieba_input_close(stream);

    const std::string text = "# skip\n\n " + std::string(256, 'y') + "\r\nlast";
    size_t failures = 0;
    for (size_t at = 0; at < 128; ++at) {
        const auto before = live_blocks;
        auto *input = xl_jieba_input_buffer(input_bytes(text), 0);
        assert(input && xl_jieba_input_line_number(input) == 0);
        injected = false;
        fail_at = at;
        int code = xl_jieba_input_next(input, model, 1);
        fail_at = 0;
        bool hit = injected;
        if (hit) {
            ++failures;
            assert(code == -1 && xl_jieba_input_next(input, nullptr, 1) == -1);
            assert(xl_jieba_input_reset(input) && !xl_jieba_input_line_number(input));
            code = xl_jieba_input_next(input, model, 1);
        }
        assert(code == 1 && xl_jieba_input_line_number(input) == 3);
        assert(static_cast<JiebaInput *>(input)->line == std::string(256, 'y'));
        assert(xl_jieba_input_next(input, nullptr, 1) == 1);
        assert(xl_jieba_input_line_number(input) == 4);
        assert(xl_jieba_input_next(input, model, 1) == 0 && xl_jieba_input_line_number(input) == 4);
        xl_jieba_input_close(input);
        if (at) assert(before == live_blocks);
        if (at && !hit) break;
    }
    assert(failures && failures < 127);
    std::cout << "Jieba row positions and failed block, " << failures << " read failures ok\n";
}

static void check_bounded_input(Model *model)
{
    // Warm up the streams before comparing live allocations.
    const std::string text = " # skip\n  " + std::string(256, 'a') + "\nend\n";
    size_t failures = 0;
    for (size_t at = 0; at < 128; ++at) {
        auto before = live_blocks;
        auto *input = xl_jieba_input_buffer(input_bytes(text), 0);
        assert(input);
        injected = false;
        fail_at = at;
        auto code = xl_jieba_input_bounded(input, model, 1, 258);
        fail_at = 0;
        bool hit = injected;
        if (hit) {
            ++failures;
            assert(code == -1 && xl_jieba_input_bounded(input, nullptr, 1, 258) == -1);
            assert(xl_jieba_input_reset(input));
            code = xl_jieba_input_bounded(input, model, 1, 258);
        }
        assert(code == 1 && static_cast<JiebaInput *>(input)->line == std::string(256, 'a'));
        xl_jieba_input_close(input);
        if (at) assert(before == live_blocks);
        if (at && !hit) break;
    }
    assert(failures && failures < 127);

    const std::string block(4096, 'x');
    const auto before = live_blocks;
    auto *stream = static_cast<JiebaInput *>(xl_jieba_input_buffer({}, 1));
    assert(stream && xl_jieba_input_bounded(stream, nullptr, 1, 8) == 0);
    for (int i = 0; i < 256; ++i) {
        assert(xl_jieba_input_feed(stream, input_bytes(block), 0));
        int code = xl_jieba_input_bounded(stream, nullptr, 1, 8);
        if (!i) {
            assert(code == -2 && stream->dropping);
            code = xl_jieba_input_bounded(stream, nullptr, 1, 8);
        }
        assert(code == 0 && stream->partial.empty() && stream->partial.capacity() < block.size());
    }
    assert(xl_jieba_input_feed(stream, XRT_BYTES_LITERAL("tail\nok\n"), 0));
    assert(xl_jieba_input_bounded(stream, nullptr, 1, 8) == 1 && stream->line == "ok");
    assert(xl_jieba_input_bounded(stream, nullptr, 1, 8) == 0);
    injected = false;
    fail_at = 1;
    assert(!xl_jieba_input_feed(stream, input_bytes(block), 0) && injected);
    fail_at = 0;
    assert(xl_jieba_input_bounded(stream, nullptr, 1, 8) == -1);
    xl_jieba_input_close(stream);
    assert(live_blocks == before);
    std::cout << "Jieba bounded input 1 MiB, " << failures << " row failures ok\n";
}

static void check_input(const char *path)
{
    injected = false;
    fail_at = 1;
    assert(!xl_jieba_input_open(path) && injected);
    fail_at = 0;
    void *handle = xl_jieba_input_open(path);
    assert(handle);
    auto *input = static_cast<JiebaInput *>(handle);
    input->stream.setstate(std::ios::badbit);
    assert(xl_jieba_input_next(handle, nullptr, 1) == -1);
    assert(xl_jieba_input_reset(handle));
    assert(xl_jieba_input_next(handle, nullptr, 1) == 1);
    std::string first(input->line);
    assert(!first.empty());
    while (xl_jieba_input_next(handle, nullptr, 1) == 1) {}
    assert(input->stream.eof() && xl_jieba_input_next(handle, nullptr, 1) == 0);
    assert(xl_jieba_input_reset(handle));
    assert(xl_jieba_input_next(handle, nullptr, 1) == 1 && first == input->line);
    xl_jieba_input_close(handle);
    void *wide = &handle;
#ifdef _WIN32
    assert(xl_jieba_wide_path("\xff", &wide) == -1 && !wide);
    assert(xl_jieba_wide_path("", &wide) == 1 && wide);
    assert(xl_jieba_wide_count(wide) == 0);
    xl_jieba_wide_free(wide);
#else
    assert(xl_jieba_wide_path(path, &wide) == 0 && !wide);
#endif
}

int main(int argc, char **argv)
{
    assert(argc == 4);
    test_separator_rollback(argv[1], argv[2]);
    check_input(argv[1]);
    const auto records = verify_records();
    verify_runes_and_ranges();
    verify_counted_keys();
    const auto inserts = insertion_failures();
    auto *dict = xl_jieba_dict_open(argv[1], "", 1);
    auto *model = xl_jieba_model_open(argv[2]);
    assert(dict && model);
    check_input_positions(model);
    check_bounded_input(model);
    // A valid prefix must not mask binary suffixes, even in a model file.
    cppjieba::EmitProbMap entries;
    auto &live = **model;
    assert(!live.LoadEmitProb(std::string("a:-1\0x", 6), entries) && entries.empty());
    assert(!xl_jieba_model_load_emissions(model, 0, "a:0,b:4.5x"));
    assert(xl_jieba_model_emission(model, 0, 'a', -3) == -3);
    check_dictionary_views(argv[1], dict, model);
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
    std::cout << "Jieba native comparison, " << records << " formatting, " << inserts << " trie and " << shares << " sharing failures ok\n";
}
