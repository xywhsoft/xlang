// The MP and full segmenters borrow the same mutable trie for their entire life.
struct Dictionary {
    std::shared_ptr<cppjieba::DictTrie> trie;
    cppjieba::MPSegment mp;
    cppjieba::FullSegment full;

    Dictionary(const char *base, const char *user, cppjieba::DictTrie::UserWordWeightOption option)
        : trie(std::make_shared<cppjieba::DictTrie>(base, user, option)), mp(trie.get()), full(trie.get()) {}
};

static_assert(cppjieba::DictTrie::WordWeightMin == 0 &&
              cppjieba::DictTrie::WordWeightMedian == 1 &&
              cppjieba::DictTrie::WordWeightMax == 2 && cppjieba::MAX_WORD_LENGTH == 512);

XL_EXPORT Dictionary *xl_jieba_dict_open(const char *base, const char *user, int option)
{
    if (option < 0 || option > 2) return nullptr;
    try {
        return new Dictionary(base, user, static_cast<cppjieba::DictTrie::UserWordWeightOption>(option));
    } catch (...) {
        return nullptr;
    }
}

XL_EXPORT void xl_jieba_dict_close(Dictionary *dict) { delete dict; }
XL_EXPORT const cppjieba::DictTrie *xl_jieba_dict_trie(const Dictionary *dict) { return dict->trie.get(); }
XL_EXPORT const cppjieba::DictTrie *xl_jieba_segmenter_trie(const JiebaHandle *owner) { return (*owner)->GetDictTrie(); }

XL_EXPORT int xl_jieba_dict_find(Dictionary *dict, const char *word)
{
    return change_dictionary([&] { return dict->trie->Find(word); });
}

XL_EXPORT int xl_jieba_dict_insert(Dictionary *dict, const char *word, int frequency, const char *tag)
{
    return change_dictionary([&] {
        if (!frequency) return dict->trie->InsertUserWord(word, tag);
        return dict->trie->InsertUserWord(word, frequency, tag);
    });
}

XL_EXPORT int xl_jieba_dict_delete(Dictionary *dict, const char *word, const char *tag)
{
    return change_dictionary([&] { return dict->trie->DeleteUserWord(word, tag); });
}

XL_EXPORT int xl_jieba_dict_load_file(Dictionary *dict, const char *path)
{
    return change_dictionary([&] {
        dict->trie->LoadUserDict(path);
        return 1;
    });
}

XL_EXPORT int xl_jieba_dict_load_words(void *handle, const char *const *words, int count)
{
    return load_entries<std::vector<std::string>>(static_cast<Dictionary *>(handle)->trie.get(), words, count);
}

XL_EXPORT int xl_jieba_dict_load_set(void *handle, const char *const *words, int count)
{
    return load_entries<std::set<std::string>>(static_cast<Dictionary *>(handle)->trie.get(), words, count);
}

XL_EXPORT int xl_jieba_dict_load_line(Dictionary *dict, const char *line)
{
    return change_dictionary([&] {
        dict->trie->InserUserDictNode(line);
        return 1;
    });
}

XL_EXPORT int xl_jieba_dict_separators(Dictionary *dict, const char *symbols)
{
    return change_dictionary([&] {
        if (!valid_separators(symbols)) return 0;
        return int(dict->mp.ResetSeparators(symbols) && dict->full.ResetSeparators(symbols));
    });
}

XL_EXPORT Words *xl_jieba_dict_cut(const Dictionary *dict, const char *text, size_t limit)
{
    return read_result<Words>([&](Words &words) { dict->mp.Cut(text, words, limit); });
}

XL_EXPORT Words *xl_jieba_dict_full(const Dictionary *dict, const char *text)
{
    return read_result<Words>([&](Words &words) { dict->full.Cut(text, words); });
}

XL_EXPORT Tagged *xl_jieba_dict_tag(const Dictionary *dict, const char *text)
{
    return read_result<Tagged>([&](Tagged &tags) { dict->mp.Tag(text, tags); });
}

XL_EXPORT std::string *xl_jieba_dict_lookup_tag(const Dictionary *dict, const char *text)
{
    return read_result<std::string>([&](std::string &tag) { tag = cppjieba::PosTagger().LookupTag(text, dict->mp); });
}

XL_EXPORT double xl_jieba_min_weight(const cppjieba::DictTrie *trie) { return trie->GetMinWeight(); }
XL_EXPORT int xl_jieba_user_scalar(const cppjieba::DictTrie *trie, uint32_t scalar)
{
    return trie->IsUserDictSingleChineseWord(scalar);
}

// A miss returns a null entry with success. The trie retains ownership.
template <class Trie>
static int trie_lookup(const Trie *trie, const char *text, void **out)
{
    *out = nullptr;
    return change_dictionary([&] {
        cppjieba::RuneStrArray runes;
        if (!cppjieba::DecodeUTF8RunesInString(text, runes)) return -1;
        *out = const_cast<cppjieba::DictUnit *>(trie->Find(runes.begin(), runes.end()));
        return 1;
    });
}

XL_EXPORT int xl_jieba_lookup(const cppjieba::DictTrie *trie, const char *text, void **out)
{
    return trie_lookup(trie, text, out);
}

XL_EXPORT const char *xl_jieba_entry_tag(const cppjieba::DictUnit *entry) { return entry->tag.c_str(); }
XL_EXPORT double xl_jieba_entry_weight(const cppjieba::DictUnit *entry) { return entry->weight; }

using WordGraph = std::vector<cppjieba::Dag>;

template <class Trie>
static WordGraph *trie_graph(const Trie *trie, const char *text, size_t limit)
{
    return read_result<WordGraph>([&](WordGraph &graph) {
        cppjieba::RuneStrArray runes;
        if (!cppjieba::DecodeUTF8RunesInString(text, runes)) throw DictionaryError();
        trie->Find(runes.begin(), runes.end(), graph, limit);
    });
}

XL_EXPORT WordGraph *xl_jieba_graph(const cppjieba::DictTrie *trie, const char *text, size_t limit)
{
    return trie_graph(trie, text, limit);
}

XL_EXPORT void xl_jieba_graph_close(WordGraph *graph) { delete graph; }
XL_EXPORT size_t xl_jieba_graph_size(const WordGraph *graph) { return graph->size(); }
XL_EXPORT double xl_jieba_graph_weight(const WordGraph *graph, size_t index) { return (*graph)[index].weight; }
XL_EXPORT size_t xl_jieba_graph_next(const WordGraph *graph, size_t index) { return (*graph)[index].nextPos; }
XL_EXPORT const cppjieba::DictUnit *xl_jieba_graph_selected(const WordGraph *graph, size_t index)
{
    return (*graph)[index].pInfo;
}

XL_EXPORT void xl_jieba_graph_node(void *handle, size_t index, unsigned int *scalar,
                                    unsigned int *offset, unsigned int *length, size_t *edges)
{
    const auto &node = (*static_cast<const WordGraph *>(handle))[index];
    *scalar = node.runestr.rune;
    *offset = node.runestr.offset;
    *length = node.runestr.len;
    *edges = node.nexts.size();
}

XL_EXPORT void xl_jieba_graph_edge(const WordGraph *graph, size_t index, size_t edge, size_t *last, void **entry)
{
    const auto &item = (*graph)[index].nexts[edge];
    *last = item.first;
    *entry = const_cast<cppjieba::DictUnit *>(item.second);
}

// Borrow the source only while the caller copies the matched span.
XL_EXPORT xstrview xl_jieba_graph_text(void *handle, const char *text, size_t start, size_t end)
{
    const auto &graph = *static_cast<const WordGraph *>(handle);
    size_t offset = graph[start].runestr.offset;
    const auto &last = graph[end].runestr;
    return {text + offset, size_t(last.offset) + last.len - offset};
}
