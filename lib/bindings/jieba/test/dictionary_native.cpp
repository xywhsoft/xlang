#include "allocation_failure.hpp"
#include "../native/jieba_binding.cpp"

// Include the C ABI boundary, so a C++ failure must become -1 before
// checking both indexes and retrying on the same dictionary.
enum class Edit { Default, Frequency, LoadLine, Replace, Prefix, LongWord };

static size_t edit_failures(const std::string &path, Edit op)
{
    const std::string key = op == Edit::LongWord ? std::string(48, 'x') :
                            op == Edit::Prefix ? u8"冷链仓区" : u8"箱";
    const char *tag = "temporary-container-label";
    const std::string line = key + " 71 " + tag;
    const bool single = op != Edit::Prefix && op != Edit::LongWord;
    const bool replacing = op == Edit::Replace;
    cppjieba::RuneStrArray runes;
    assert(cppjieba::DecodeUTF8RunesInString(key, runes));
    for (size_t step = 1; step <= 512; ++step) {
        size_t baseline = live_blocks;
        auto *dict = xl_jieba_dict_open(path.c_str(), "", 1);
        assert(dict);
        auto *trie = xl_jieba_dict_trie(dict);
        if (replacing) assert(xl_jieba_dict_insert(dict, key.c_str(), 9, "old") == 1);
        const auto *before = trie->Find(runes.begin(), runes.end());
        assert((before != nullptr) == replacing);
        auto update = [&] {
            if (op == Edit::LoadLine) return xl_jieba_dict_load_line(dict, line.c_str());
            return xl_jieba_dict_insert(dict, key.c_str(), op == Edit::Default ? 0 : 71, tag);
        };
        injected = false;
        fail_at = step;
        int status = update();
        fail_at = 0;
        if (injected) {
            assert(status == -1);
            const auto *after = trie->Find(runes.begin(), runes.end());
            assert(after == before && (!after || after->tag == "old"));
            assert(trie->IsUserDictSingleChineseWord(0x7bb1) == replacing);
            assert(xl_jieba_dict_find(dict, u8"冷链") && xl_jieba_dict_find(dict, u8"冷链配送"));
            status = update();
        }
        const auto *entry = trie->Find(runes.begin(), runes.end());
        assert(status == 1 && entry && entry->tag == tag);
        assert(trie->IsUserDictSingleChineseWord(0x7bb1) == single);
        assert(xl_jieba_dict_delete(dict, key.c_str(), "") == 1);
        assert(!trie->Find(runes.begin(), runes.end()) && !trie->IsUserDictSingleChineseWord(0x7bb1));
        xl_jieba_dict_close(dict);
        assert(live_blocks == baseline);
        if (!injected) return step - 1;
    }
    assert(false && "incomplete fault sweep");
    return 0;
}

static void dictionary_edit_recovery(const std::string &path)
{
    size_t failures = 0;
    for (auto op : {Edit::Default, Edit::Frequency, Edit::LoadLine, Edit::Replace, Edit::Prefix, Edit::LongWord}) {
        size_t count = edit_failures(path, op);
        assert(count > 0);
        failures += count;
    }
    std::cout << "Jieba single-word rollback and " << failures << " allocation failures ok\n";
}

// The supplied user file has one row longer than the short-string buffer.
// A failed getline may set badbit instead of propagating std::bad_alloc.
static void user_file_failures(const std::string &path, const char *extra)
{
    size_t failures = 0;
    for (size_t step = 1; step <= 512; ++step) {
        auto *dict = xl_jieba_dict_open(path.c_str(), "", 1);
        assert(dict && !xl_jieba_dict_find(dict, u8"紫晶航星站"));
        injected = false;
        fail_at = step;
        int status = xl_jieba_dict_load_file(dict, extra);
        fail_at = 0;
        if (status == -1) {
            assert(injected && !xl_jieba_dict_find(dict, u8"紫晶航星站"));
            assert(xl_jieba_dict_load_file(dict, extra) == 1);
            ++failures;
        } else {
            assert(status == 1);
        }
        assert(xl_jieba_dict_find(dict, u8"紫晶航星站"));
        xl_jieba_dict_close(dict);
        if (!injected) {
            assert(failures > 0);
            std::cout << "Jieba user file read and " << failures << " allocation failures ok\n";
            return;
        }
    }
    assert(false && "incomplete user file sweep");
}

static void local_vector_recovery()
{
    cppjieba::Unicode original(48, 9);
    cppjieba::Unicode copy(32, 7);
    const size_t baseline = live_blocks;
    for (int op = 0; op < 3; ++op) {
        fail_at = op == 2 ? 2 : 1;
        try {
            if (op == 0) copy = original;
            if (op == 1) copy.reserve(96);
            if (op == 2) cppjieba::Unicode growing(48, 1);
            assert(false && "expected allocation failure");
        } catch (const std::bad_alloc &) {
            assert(!fail_at && live_blocks == baseline);
            assert(copy.size() == 32 && copy[0] == 7 && copy[31] == 7);
        }
    }
    copy.push_back(copy[0]);
    assert(copy.size() == 33 && copy[32] == 7);
    copy = original;
    assert(copy.size() == 48 && copy[47] == 9);
}

static void buffered_input_failures()
{
    std::string data(16384, 'x');
    data.push_back('\n');
    xbytesview bytes{reinterpret_cast<cbytes>(&data[0]), data.size()};
    xbytesview empty{nullptr, 0};
    assert(!xl_jieba_input_buffer(bytes, 1));
    fail_at = 1;
    assert(!xl_jieba_input_buffer(bytes, 0));
    fail_at = 0;

    // The input owns a copy. A failed getline must not be reported as EOF.
    auto *memory = xl_jieba_input_buffer(bytes, 0);
    assert(memory);
    data[0] = 'y';
    injected = false;
    fail_at = 1;
    const int result = xl_jieba_input_next(memory, nullptr, 1);
    fail_at = 0;
    assert(injected && result < 0);
    assert(xl_jieba_input_reset(memory));
    assert(xl_jieba_input_next(memory, nullptr, 1) == 1);
    auto line = xl_jieba_input_value(memory);
    assert(line.Size == 16384 && line.Data[0] == 'x');
    xl_jieba_input_close(memory);

    auto *chunks = xl_jieba_input_buffer(empty, 1);
    assert(chunks);
    assert(!xl_jieba_input_feed(chunks, bytes, 0));
    assert(xl_jieba_input_next(chunks, nullptr, 1) == 0);
    xbytesview prefix{bytes.Data, 3};
    assert(xl_jieba_input_feed(chunks, prefix, 0));
    injected = false;
    fail_at = 1;
    const int accepted = xl_jieba_input_feed(chunks, bytes, 0);
    fail_at = 0;
    assert(injected && !accepted);
    assert(xl_jieba_input_feed(chunks, bytes, 0));
    assert(xl_jieba_input_next(chunks, nullptr, 1) == 1);
    line = xl_jieba_input_value(chunks);
    assert(line.Size == 16387 && line.Data[0] == 'y' && line.Data[3] == 'y');
    assert(xl_jieba_input_next(chunks, nullptr, 1) == 0);
    assert(xl_jieba_input_feed(chunks, empty, 1));
    assert(xl_jieba_input_next(chunks, nullptr, 1) == 0);
    assert(!xl_jieba_input_feed(chunks, bytes, 0));
    xl_jieba_input_close(chunks);
    std::cout << "Jieba buffered input allocation recovery ok\n";
}

// Use the abstract interface from the locked headers as the reference for
// custom cutters. PosTagger forwards the sentence once and keeps duplicates.
class ScannedFields final : public cppjieba::SegmentTagged {
public:
    const cppjieba::DictTrie *dict;
    std::vector<std::string> words;
    mutable size_t calls = 0;
    mutable std::string input;

    explicit ScannedFields(const cppjieba::DictTrie *value) : dict(value) {}
    const cppjieba::DictTrie *GetDictTrie() const override { return dict; }
    void Cut(const std::string &text, std::vector<std::string> &out) const override {
        input = text;
        ++calls;
        out = words;
    }
    bool Tag(const std::string &text, Tagged &out) const override {
        return cppjieba::PosTagger().Tag(text, out, *this);
    }
};

static void custom_tags(const std::string &path)
{
    auto *dictionary = xl_jieba_dict_open(path.c_str(), "", 1);
    assert(dictionary && xl_jieba_dict_insert(dictionary, "A-17", 400, "sku") == 1);
    {
        ScannedFields segment(dictionary->trie.get());
        Tagged tags;
        assert(!segment.Tag("", tags) && tags.empty() && segment.calls == 1);
        segment.words = {u8"冷链", u8"配送", "A-17", "005", "A-17", "", std::string("A-17\0x", 6)};
        const std::string label("batch\0tail", 10);
        assert(segment.Tag(label, tags) && segment.input == label && segment.calls == 2);
        assert(tags.size() == segment.words.size());
        for (size_t i = 0; i < tags.size(); ++i) {
            const auto &word = segment.words[i];
            auto *value = static_cast<std::string *>(xl_jieba_dict_lookup_tag_view(
                dictionary, xstrview{word.data(), word.size()}));
            assert(value && tags[i].first == word && tags[i].second == *value);
            delete value;
        }
        assert(tags[0].second == "n" && tags[1].second == "v" && tags[2].second == "sku");
        assert(tags[3].second == "m" && tags[5].second == "x" && tags[6].second == "eng");
    }
    xl_jieba_dict_close(dictionary);
    std::cout << "Jieba custom cuts agree with SDK PosTagger\n";
}

int main(int argc, char **argv)
{
    assert(argc == 3);
    buffered_input_failures();
    assert(!xl_jieba_dict_open(argv[1], "", -1));
    assert(!xl_jieba_dict_open(argv[2], "", 0));
    // The last record grows the line buffer past the small-string limit.
    // Even a stream that converts bad_alloc into badbit must not publish
    // only the preceding records. Check that a failed refresh retains all.
    const std::string primary(argv[1]);
    const auto pos = primary.find_last_of("/\\");
    const auto path = primary.substr(0, pos + 1) + "../examples/logistics.utf8";
    custom_tags(path);
    local_vector_recovery();
    dictionary_edit_recovery(path);
    user_file_failures(path, argv[1]);
    assert(xl_jieba_refresh_dictionary(path.c_str()) == 1);
    size_t rejected = 0;
    for (size_t i = 1; i < 512; ++i) {
        injected = false;
        fail_at = i;
        int status = xl_jieba_refresh_dictionary(path.c_str());
        fail_at = 0;
        bool hit = injected;
        auto *snapshot = xl_jieba_dict_open(path.c_str(), "", 1);
        assert(snapshot && xl_jieba_dict_find(snapshot, u8"冷链配送"));
        xl_jieba_dict_close(snapshot);
        if (!hit) {
            assert(status == 1);
            break;
        }
        if (status < 0) ++rejected;
    }
    assert(rejected > 8 && rejected < 511);
    assert(xl_jieba_evict_dictionary(path.c_str()) == 1);
    std::cout << "Jieba dictionary refresh failures checked " << rejected << '\n';

    // Populate the upstream per-path base cache before testing instance allocation.
    assert(xl_jieba_refresh_dictionary(nullptr) == -1);
    assert(xl_jieba_evict_dictionary("") == -1);
    assert(xl_jieba_refresh_dictionary(argv[1]) == 1);
    auto *first = xl_jieba_dict_open(argv[1], "", 1);
    assert(first && xl_jieba_dict_find(first, u8"紫晶航星站"));
    fail_at = 1;
    assert(xl_jieba_refresh_dictionary(argv[1]) == -1 && !fail_at);
    assert(xl_jieba_evict_dictionary(argv[1]) == 1);
    assert(xl_jieba_evict_dictionary(argv[1]) == 0);
    assert(xl_jieba_dict_find(first, u8"紫晶航星站"));
    xl_jieba_dict_close(first);
    std::cout << "Jieba dictionary cache allocation rollback ok\n";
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
