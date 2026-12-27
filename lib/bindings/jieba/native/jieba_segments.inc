// When the SDK opens its own files, the trie belongs to the engine. For
// shared inputs it belongs to the supplied dictionary, not to the engine.
// Keep that distinction when a consumer asks for another read-only view.
using DictionaryRef = std::shared_ptr<const cppjieba::DictTrie>;

template <class Engine>
struct Segment {
    DictionaryRef dictionary;
    Model model;
    JiebaHandle owner;
    std::shared_ptr<Engine> engine;

    explicit Segment(DictionaryRef dict)
        : dictionary(std::move(dict)), engine(std::make_shared<Engine>(dictionary.get())) {}
    explicit Segment(const Model *source)
        : model(*source), engine(std::make_shared<Engine>(model.get())) {}
    Segment(const JiebaHandle *source, const char *stop)
        : owner(*source), engine(std::make_shared<Engine>(*owner, stop)) {}

    template <class... Extras>
    Segment(DictionaryRef dict, const Model *source, Extras... extras)
        : dictionary(std::move(dict)), model(*source),
          engine(std::make_shared<Engine>(dictionary.get(), model.get(), extras...)) {}

    template <class... Paths>
    explicit Segment(const char *first, Paths... paths)
        : engine(std::make_shared<Engine>(first, paths...)) {}

    DictionaryRef view() const
    {
        if (dictionary) return dictionary;
        return DictionaryRef(engine, engine->GetDictTrie());
    }
};

using MP = Segment<cppjieba::MPSegment>;
using Full = Segment<cppjieba::FullSegment>;
using Hmm = Segment<cppjieba::HMMSegment>;
using Mixed = Segment<cppjieba::MixSegment>;
using Query = Segment<cppjieba::QuerySegment>;
using Extractor = Segment<cppjieba::KeywordExtractor>;
using Ranker = Segment<cppjieba::TextRankExtractor>;

template <class T, class... Args>
static T *new_handle(Args... args)
{
    try {
        return new T(args...);
    } catch (...) {
        return nullptr;
    }
}

XL_EXPORT DictionaryRef *xl_jieba_view_segmenter(const JiebaHandle *owner)
{
    return new_handle<DictionaryRef>(*owner, (*owner)->GetDictTrie());
}

XL_EXPORT DictionaryRef *xl_jieba_view_dictionary(const Dictionary *dict)
{
    return new_handle<DictionaryRef>(dict->trie);
}

XL_EXPORT DictionaryRef *xl_jieba_view_mp(const MP *segment)
{
    return new_handle<DictionaryRef>(segment->view());
}

XL_EXPORT DictionaryRef *xl_jieba_view_mix(const Mixed *segment)
{
    return new_handle<DictionaryRef>(segment->view());
}

XL_EXPORT const cppjieba::DictTrie *xl_jieba_view_trie(const DictionaryRef *view)
{
    return view->get();
}

XL_EXPORT void xl_jieba_view_close(DictionaryRef *view) { delete view; }

XL_EXPORT MP *xl_jieba_mp_from_view(const DictionaryRef *view) { return new_handle<MP>(*view); }
XL_EXPORT Full *xl_jieba_full_from_view(const DictionaryRef *view) { return new_handle<Full>(*view); }

XL_EXPORT Mixed *xl_jieba_mix_from_view(const DictionaryRef *view, const Model *model)
{
    return new_handle<Mixed>(*view, model);
}

XL_EXPORT Query *xl_jieba_query_from_view(const DictionaryRef *view, const Model *model)
{
    return new_handle<Query>(*view, model);
}

XL_EXPORT Extractor *xl_jieba_tfidf_from_view(const DictionaryRef *view, const Model *model,
                                              const char *idf, const char *stop)
{
    return new_handle<Extractor>(*view, model, idf, stop);
}

XL_EXPORT Ranker *xl_jieba_text_rank_from_view(const DictionaryRef *view, const Model *model,
                                               const char *stop)
{
    return new_handle<Ranker>(*view, model, stop);
}

template <class T>
static int reset_symbols(T *segment, xstrview source)
{
    return change_dictionary([&] {
        auto symbols = counted_text(source);
        return valid_separators(symbols) && segment->engine->ResetSeparators(symbols);
    });
}

XL_EXPORT MP *xl_jieba_mp_open(const char *path, const char *user) { return new_handle<MP>(path, user); }
XL_EXPORT MP *xl_jieba_mp_share(const Dictionary *dict) { return new_handle<MP>(dict->trie); }
XL_EXPORT void xl_jieba_mp_close(MP *segment) { delete segment; }
XL_EXPORT int xl_jieba_mp_reset_view(void *handle, xstrview symbols_view)
{
    auto segment = static_cast<MP *>(handle);
    return reset_symbols(segment, symbols_view);
}

XL_EXPORT int xl_jieba_mp_reset(MP *segment, const char *symbols)
{
    return xl_jieba_mp_reset_view(legacy_handle(segment), legacy_text(symbols));
}
XL_EXPORT const cppjieba::DictTrie *xl_jieba_mp_trie(const MP *segment) { return segment->engine->GetDictTrie(); }
XL_EXPORT int xl_jieba_mp_user_scalar(const MP *segment, uint32_t scalar)
{
    return segment->engine->IsUserDictSingleChineseWord(scalar);
}

XL_EXPORT void *xl_jieba_mp_cut_view(void *handle, xstrview text, size_t limit)
{
    auto segment = static_cast<const MP *>(handle);
    return read_result<Words>([&](Words &words) { segment->engine->Cut(counted_text(text), words, limit); });
}

XL_EXPORT Words *xl_jieba_mp_cut(const MP *segment, const char *text, size_t limit)
{
    return static_cast<Words *>(xl_jieba_mp_cut_view(legacy_handle(segment), legacy_text(text), limit));
}

XL_EXPORT void *xl_jieba_mp_tag_view(void *handle, xstrview text)
{
    auto segment = static_cast<const MP *>(handle);
    return read_result<Tagged>([&](Tagged &tags) { segment->engine->Tag(counted_text(text), tags); });
}

XL_EXPORT Tagged *xl_jieba_mp_tag(const MP *segment, const char *text)
{
    return static_cast<Tagged *>(xl_jieba_mp_tag_view(legacy_handle(segment), legacy_text(text)));
}

XL_EXPORT void *xl_jieba_mp_lookup_view(void *handle, xstrview text)
{
    auto segment = static_cast<const MP *>(handle);
    return read_result<std::string>([&](std::string &tag) { tag = cppjieba::PosTagger().LookupTag(counted_text(text), *segment->engine); });
}

XL_EXPORT std::string *xl_jieba_mp_lookup(const MP *segment, const char *text)
{
    return static_cast<std::string *>(xl_jieba_mp_lookup_view(legacy_handle(segment), legacy_text(text)));
}

XL_EXPORT Full *xl_jieba_full_open(const char *path) { return new_handle<Full>(path); }
XL_EXPORT Full *xl_jieba_full_share(const Dictionary *dict) { return new_handle<Full>(dict->trie); }
XL_EXPORT void xl_jieba_full_close(Full *segment) { delete segment; }
XL_EXPORT int xl_jieba_full_reset_view(void *handle, xstrview symbols_view)
{
    auto segment = static_cast<Full *>(handle);
    return reset_symbols(segment, symbols_view);
}

XL_EXPORT int xl_jieba_full_reset(Full *segment, const char *symbols)
{
    return xl_jieba_full_reset_view(legacy_handle(segment), legacy_text(symbols));
}
XL_EXPORT void *xl_jieba_full_cut_view(void *handle, xstrview text)
{
    auto segment = static_cast<const Full *>(handle);
    return read_result<Words>([&](Words &words) { segment->engine->Cut(counted_text(text), words); });
}

XL_EXPORT Words *xl_jieba_full_cut(const Full *segment, const char *text)
{
    return static_cast<Words *>(xl_jieba_full_cut_view(legacy_handle(segment), legacy_text(text)));
}

XL_EXPORT Hmm *xl_jieba_hmm_open(const char *path) { return new_handle<Hmm>(path); }
XL_EXPORT Hmm *xl_jieba_hmm_share(const Model *model) { return new_handle<Hmm>(model); }
XL_EXPORT void xl_jieba_hmm_close(Hmm *segment) { delete segment; }
XL_EXPORT int xl_jieba_hmm_reset_view(void *handle, xstrview symbols_view)
{
    auto segment = static_cast<Hmm *>(handle);
    return reset_symbols(segment, symbols_view);
}

XL_EXPORT int xl_jieba_hmm_reset(Hmm *segment, const char *symbols)
{
    return xl_jieba_hmm_reset_view(legacy_handle(segment), legacy_text(symbols));
}
XL_EXPORT void *xl_jieba_hmm_cut_view(void *handle, xstrview text)
{
    auto segment = static_cast<const Hmm *>(handle);
    return read_result<Words>([&](Words &words) { segment->engine->Cut(counted_text(text), words); });
}

XL_EXPORT Words *xl_jieba_hmm_cut(const Hmm *segment, const char *text)
{
    return static_cast<Words *>(xl_jieba_hmm_cut_view(legacy_handle(segment), legacy_text(text)));
}

XL_EXPORT Mixed *xl_jieba_mix_open(const char *dict, const char *model, const char *user)
{
    return new_handle<Mixed>(dict, model, user);
}

XL_EXPORT Mixed *xl_jieba_mix_share(const Dictionary *dict, const Model *model)
{
    return new_handle<Mixed>(dict->trie, model);
}

XL_EXPORT void xl_jieba_mix_close(Mixed *segment) { delete segment; }
XL_EXPORT int xl_jieba_mix_reset_view(void *handle, xstrview symbols_view)
{
    auto segment = static_cast<Mixed *>(handle);
    return reset_symbols(segment, symbols_view);
}

XL_EXPORT int xl_jieba_mix_reset(Mixed *segment, const char *symbols)
{
    return xl_jieba_mix_reset_view(legacy_handle(segment), legacy_text(symbols));
}
XL_EXPORT const cppjieba::DictTrie *xl_jieba_mix_trie(const Mixed *segment) { return segment->engine->GetDictTrie(); }
XL_EXPORT void *xl_jieba_mix_cut_view(void *handle, xstrview text, int hmm)
{
    auto segment = static_cast<const Mixed *>(handle);
    return read_result<Words>([&](Words &words) { segment->engine->Cut(counted_text(text), words, hmm != 0); });
}

XL_EXPORT Words *xl_jieba_mix_cut(const Mixed *segment, const char *text, int hmm)
{
    return static_cast<Words *>(xl_jieba_mix_cut_view(legacy_handle(segment), legacy_text(text), hmm));
}

XL_EXPORT void *xl_jieba_mix_tag_view(void *handle, xstrview text)
{
    auto segment = static_cast<const Mixed *>(handle);
    return read_result<Tagged>([&](Tagged &tags) { segment->engine->Tag(counted_text(text), tags); });
}

XL_EXPORT Tagged *xl_jieba_mix_tag(const Mixed *segment, const char *text)
{
    return static_cast<Tagged *>(xl_jieba_mix_tag_view(legacy_handle(segment), legacy_text(text)));
}

XL_EXPORT void *xl_jieba_mix_lookup_view(void *handle, xstrview text)
{
    auto segment = static_cast<const Mixed *>(handle);
    return read_result<std::string>([&](std::string &tag) { tag = segment->engine->LookupTag(counted_text(text)); });
}

XL_EXPORT std::string *xl_jieba_mix_lookup(const Mixed *segment, const char *text)
{
    return static_cast<std::string *>(xl_jieba_mix_lookup_view(legacy_handle(segment), legacy_text(text)));
}

XL_EXPORT Query *xl_jieba_query_open(const char *dict, const char *model, const char *user)
{
    return new_handle<Query>(dict, model, user);
}

XL_EXPORT Query *xl_jieba_query_share(const Dictionary *dict, const Model *model)
{
    return new_handle<Query>(dict->trie, model);
}

XL_EXPORT void xl_jieba_query_close(Query *segment) { delete segment; }
XL_EXPORT int xl_jieba_query_reset_view(void *handle, xstrview symbols_view)
{
    auto segment = static_cast<Query *>(handle);
    return reset_symbols(segment, symbols_view);
}

XL_EXPORT int xl_jieba_query_reset(Query *segment, const char *symbols)
{
    return xl_jieba_query_reset_view(legacy_handle(segment), legacy_text(symbols));
}
XL_EXPORT void *xl_jieba_query_cut_view(void *handle, xstrview text, int hmm)
{
    auto segment = static_cast<const Query *>(handle);
    return read_result<Words>([&](Words &words) { segment->engine->Cut(counted_text(text), words, hmm != 0); });
}

XL_EXPORT Words *xl_jieba_query_cut(const Query *segment, const char *text, int hmm)
{
    return static_cast<Words *>(xl_jieba_query_cut_view(legacy_handle(segment), legacy_text(text), hmm));
}

XL_EXPORT Extractor *xl_jieba_tfidf_open(const char *dict, const char *model, const char *idf,
                                          const char *stop, const char *user)
{
    return new_handle<Extractor>(dict, model, idf, stop, user);
}

XL_EXPORT Extractor *xl_jieba_tfidf_share(const Dictionary *dict, const Model *model,
                                           const char *idf, const char *stop)
{
    return new_handle<Extractor>(dict->trie, model, idf, stop);
}

XL_EXPORT void xl_jieba_tfidf_close(Extractor *extractor) { delete extractor; }
XL_EXPORT void *xl_jieba_tfidf_extract_view(void *handle, xstrview text, size_t limit)
{
    auto extractor = static_cast<const Extractor *>(handle);
    return read_result<Keywords>([&](Keywords &items) { extractor->engine->Extract(counted_text(text), items, limit); });
}

XL_EXPORT Keywords *xl_jieba_tfidf_extract(const Extractor *extractor, const char *text, size_t limit)
{
    return static_cast<Keywords *>(xl_jieba_tfidf_extract_view(legacy_handle(extractor), legacy_text(text), limit));
}

XL_EXPORT Ranker *xl_jieba_text_rank_open(const char *dict, const char *model, const char *stop, const char *user)
{
    return new_handle<Ranker>(dict, model, stop, user);
}

XL_EXPORT Ranker *xl_jieba_text_rank_share(const Dictionary *dict, const Model *model, const char *stop)
{
    return new_handle<Ranker>(dict->trie, model, stop);
}

XL_EXPORT Ranker *xl_jieba_text_rank_from_segmenter(const JiebaHandle *owner, const char *stop)
{
    return new_handle<Ranker>(owner, stop);
}

XL_EXPORT void xl_jieba_text_rank_close(Ranker *ranker) { delete ranker; }
