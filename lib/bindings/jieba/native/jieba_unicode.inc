struct RuneText {
    std::string text;
    cppjieba::RuneStrArray runes;

    explicit RuneText(xstrview source) : text(source.Data ? source.Data : "", source.Size)
    {
        if (source.Size > UINT32_MAX || !cppjieba::DecodeUTF8RunesInString(text, runes)) throw DictionaryError();
    }
};

XL_EXPORT void *xl_jieba_runes_open(xstrview source) { return new_handle<RuneText>(source); }
XL_EXPORT void xl_jieba_runes_close(RuneText *text) { delete text; }
XL_EXPORT size_t xl_jieba_runes_size(const RuneText *text) { return text->runes.size(); }

XL_EXPORT void xl_jieba_rune_info(void *handle, size_t index, unsigned int *scalar,
                                   unsigned int *offset, unsigned int *length)
{
    const auto &rune = static_cast<const RuneText *>(handle)->runes[index];
    *scalar = rune.rune;
    *offset = rune.offset;
    *length = rune.len;
}

XL_EXPORT void xl_jieba_decode_rune(xbytesview data, unsigned int *scalar, unsigned int *length)
{
    auto result = cppjieba::DecodeUTF8ToRune(reinterpret_cast<const char *>(data.Data), data.Size);
    *scalar = result.rune;
    *length = result.len;
}

XL_EXPORT int xl_jieba_single_word(xstrview text)
{
    return change_dictionary([&] { return cppjieba::IsSingleWord(std::string(text.Data ? text.Data : "", text.Size)); });
}

XL_EXPORT int xl_jieba_range_ascii(const RuneText *text, size_t first, size_t end)
{
    auto start = text->runes.begin();
    return cppjieba::WordRange(start + first, start + end - 1).IsAllAscii();
}

XL_EXPORT Words *xl_jieba_range_word(const RuneText *text, size_t first, size_t end)
{
    return read_result<Words>([&](Words &out) {
        auto start = text->runes.begin();
        out.push_back(cppjieba::GetWordFromRunes(text->text, start + first, start + end - 1));
    });
}

XL_EXPORT xstrview xl_jieba_word_view(void *items, size_t i)
{
    const auto &word = (*static_cast<const Words *>(items))[i].word;
    return {word.data(), word.size()};
}

template <class T, class... Args>
static Words *cut_range(const T *segment, const RuneText *text, size_t first, size_t end, Args... args)
{
    return read_result<Words>([&](Words &out) {
        if (first > end || end > text->runes.size()) throw DictionaryError();
        if (first == end) return;
        const auto start = text->runes.begin();
        std::vector<cppjieba::WordRange> ranges;
        segment->engine.Cut(start + first, start + end, ranges, args...);
        out.reserve(ranges.size());
        cppjieba::GetWordsFromWordRanges(text->text, ranges, out);
    });
}

XL_EXPORT Words *xl_jieba_mp_range(const MP *segment, const RuneText *text, size_t first, size_t end, size_t limit)
{
    return cut_range(segment, text, first, end, limit);
}

XL_EXPORT Words *xl_jieba_full_range(const Full *segment, const RuneText *text, size_t first, size_t end)
{
    return cut_range(segment, text, first, end);
}

XL_EXPORT Words *xl_jieba_hmm_range(const Hmm *segment, const RuneText *text, size_t first, size_t end)
{
    return cut_range(segment, text, first, end);
}

XL_EXPORT Words *xl_jieba_mix_range(const Mixed *segment, const RuneText *text, size_t first, size_t end, int hmm)
{
    return cut_range(segment, text, first, end, hmm != 0);
}

XL_EXPORT Words *xl_jieba_query_range(const Query *segment, const RuneText *text, size_t first, size_t end, int hmm)
{
    return cut_range(segment, text, first, end, hmm != 0);
}

struct Filter {
    std::unordered_set<cppjieba::Rune> symbols;
    std::string text;
    cppjieba::PreFilter filter;

    Filter(xstrview source, xstrview separators)
        : text(source.Data ? source.Data : "", source.Size), filter(symbols, text)
    {
        cppjieba::RuneStrArray entries;
        if (!cppjieba::DecodeUTF8RunesInString(separators.Data, separators.Size, entries)) throw DictionaryError();
        for (const auto &item : entries) symbols.insert(item.rune);
    }
};

XL_EXPORT void *xl_jieba_filter_open(xstrview text, xstrview symbols) { return new_handle<Filter>(text, symbols); }
XL_EXPORT void xl_jieba_filter_close(Filter *filter) { delete filter; }
XL_EXPORT int xl_jieba_filter_has_next(const Filter *filter) { return filter->filter.HasNext(); }
XL_EXPORT Words *xl_jieba_filter_next(Filter *filter)
{
    return read_result<Words>([&](Words &out) {
        if (filter->filter.HasNext()) {
            auto range = filter->filter.Next();
            out.push_back(cppjieba::GetWordFromRunes(filter->text, range.begin, range.end - 1));
        }
    });
}
