#include <limonp/Logging.hpp>
#include <cstring>
#include <map>
#include <memory>
#include <sstream>
#include <locale>
#include <stdexcept>
#include <string>
#include <vector>
#include "../include/jieba_binding_abi.h"

// CppJieba's file parsing uses fatal checks. Convert failures to a C API
// error while keeping the upstream headers and algorithm intact.
struct DictionaryError : std::runtime_error {
    DictionaryError() : std::runtime_error("Invalid CppJieba dictionary or model") {}
    template <class T> DictionaryError &operator<<(const T &) { return *this; }
};
#undef XCHECK
#define XCHECK(condition) if (!(condition)) throw DictionaryError()
#include <cppjieba/Jieba.hpp>
#include <cppjieba/TextRankExtractor.hpp>
#undef XCHECK

#ifdef XL_SERVICE_BUILD_DLL
#define XL_EXPORT extern "C" __declspec(dllexport)
#else
#define XL_EXPORT extern "C" __attribute__((visibility("default")))
#endif

using JiebaHandle = std::shared_ptr<cppjieba::Jieba>;
using Words = std::vector<cppjieba::Word>;
using Tagged = std::vector<std::pair<std::string, std::string>>;
using Keywords = std::vector<cppjieba::KeywordExtractor::Word>;

template <class Result, class Read>
static Result *read_result(Read read)
{
    try {
        auto result = std::make_unique<Result>();
        read(*result);
        return result.release();
    } catch (...) {
        return nullptr;
    }
}

template <class Change>
static int change_dictionary(Change change)
{
    try {
        return change();
    } catch (...) {
        return -1;
    }
}

XL_EXPORT JiebaHandle *xl_jieba_open(const char *directory)
{
    try {
        std::string prefix = std::string(directory) + '/';
        return new JiebaHandle(std::make_shared<cppjieba::Jieba>(prefix + "jieba.dict.utf8", prefix + "hmm_model.utf8",
                                  prefix + "user.dict.utf8", prefix + "idf.utf8",
                                  prefix + "stop_words.utf8"));
    } catch (...) {
        return nullptr;
    }
}

XL_EXPORT JiebaHandle *xl_jieba_open_files(const char *dictionary, const char *model,
                                             const char *user_dict, const char *idf, const char *stop_words)
{
    try {
        return new JiebaHandle(std::make_shared<cppjieba::Jieba>(dictionary, model, user_dict, idf, stop_words));
    } catch (...) {
        return nullptr;
    }
}

XL_EXPORT void xl_jieba_close(JiebaHandle *jieba) { delete jieba; }

// The C++ SDK accepts counted strings. Keep C-string wrappers for existing
// binaries and do all potentially throwing work inside read_result().
static std::string counted_text(xstrview text)
{
    if (text.Size > UINT32_MAX || (!text.Data && text.Size)) throw DictionaryError();
    return std::string(text.Data ? text.Data : "", text.Size);
}

// xlang point has the exact C ABI void*. View functions immediately recover
// const access. The original exported signatures stay source-compatible.
template <class T> static void *legacy_handle(const T *owner)
{
    return const_cast<T *>(owner);
}

static xstrview legacy_text(const char *text)
{
    return {text, text ? std::strlen(text) : 0};
}

XL_EXPORT void *xl_jieba_cut_precise_view(void *handle, xstrview text, int hmm)
{
    auto jieba = static_cast<const JiebaHandle *>(handle);
    return read_result<Words>([&](Words &words) { (*jieba)->Cut(counted_text(text), words, hmm != 0); });
}

XL_EXPORT Words *xl_jieba_cut_precise(const JiebaHandle *jieba, const char *text, int hmm)
{
    return static_cast<Words *>(xl_jieba_cut_precise_view(legacy_handle(jieba), legacy_text(text), hmm));
}

XL_EXPORT void *xl_jieba_cut_all_view(void *handle, xstrview text)
{
    auto jieba = static_cast<const JiebaHandle *>(handle);
    return read_result<Words>([&](Words &words) { (*jieba)->CutAll(counted_text(text), words); });
}

XL_EXPORT Words *xl_jieba_cut_all(const JiebaHandle *jieba, const char *text)
{
    return static_cast<Words *>(xl_jieba_cut_all_view(legacy_handle(jieba), legacy_text(text)));
}

XL_EXPORT void *xl_jieba_cut_search_view(void *handle, xstrview text, int hmm)
{
    auto jieba = static_cast<const JiebaHandle *>(handle);
    return read_result<Words>([&](Words &words) { (*jieba)->CutForSearch(counted_text(text), words, hmm != 0); });
}

XL_EXPORT Words *xl_jieba_cut_search(const JiebaHandle *jieba, const char *text, int hmm)
{
    return static_cast<Words *>(xl_jieba_cut_search_view(legacy_handle(jieba), legacy_text(text), hmm));
}

XL_EXPORT void *xl_jieba_cut_hmm_view(void *handle, xstrview text)
{
    auto jieba = static_cast<const JiebaHandle *>(handle);
    return read_result<Words>([&](Words &words) { (*jieba)->CutHMM(counted_text(text), words); });
}

XL_EXPORT Words *xl_jieba_cut_hmm(const JiebaHandle *jieba, const char *text)
{
    return static_cast<Words *>(xl_jieba_cut_hmm_view(legacy_handle(jieba), legacy_text(text)));
}

XL_EXPORT void *xl_jieba_cut_small_view(void *handle, xstrview text, size_t limit)
{
    auto jieba = static_cast<const JiebaHandle *>(handle);
    return read_result<Words>([&](Words &words) { (*jieba)->CutSmall(counted_text(text), words, limit); });
}

XL_EXPORT Words *xl_jieba_cut_small(const JiebaHandle *jieba, const char *text, size_t limit)
{
    return static_cast<Words *>(xl_jieba_cut_small_view(legacy_handle(jieba), legacy_text(text), limit));
}

// Preserve the entry point used by standalone programs built with jieba 2.0.
XL_EXPORT Words *xl_jieba_cut(const JiebaHandle *jieba, const char *text, int mode, int hmm)
{
    if (mode == 0) return xl_jieba_cut_precise(jieba, text, hmm);
    if (mode == 1) return xl_jieba_cut_all(jieba, text);
    return xl_jieba_cut_search(jieba, text, hmm);
}

XL_EXPORT void xl_jieba_words_free(Words *words) { delete words; }
XL_EXPORT size_t xl_jieba_words_count(const Words *words) { return words->size(); }
XL_EXPORT const char *xl_jieba_word(const Words *words, size_t index)
{
    return (*words)[index].word.c_str();
}

XL_EXPORT size_t xl_jieba_offset(const Words *words, size_t index)
{
    return (*words)[index].offset;
}

XL_EXPORT size_t xl_jieba_rune_offset(const Words *words, size_t index) { return (*words)[index].unicode_offset; }
XL_EXPORT size_t xl_jieba_rune_length(const Words *words, size_t index) { return (*words)[index].unicode_length; }

XL_EXPORT void *xl_jieba_tag_view(void *handle, xstrview text)
{
    auto jieba = static_cast<const JiebaHandle *>(handle);
    return read_result<Tagged>([&](Tagged &tags) { (*jieba)->Tag(counted_text(text), tags); });
}

XL_EXPORT Tagged *xl_jieba_tag(const JiebaHandle *jieba, const char *text)
{
    return static_cast<Tagged *>(xl_jieba_tag_view(legacy_handle(jieba), legacy_text(text)));
}

XL_EXPORT void xl_jieba_tags_free(Tagged *tags) { delete tags; }
XL_EXPORT size_t xl_jieba_tags_count(const Tagged *tags) { return tags->size(); }
XL_EXPORT const char *xl_jieba_tag_text(const Tagged *tags, size_t index) { return (*tags)[index].first.c_str(); }
XL_EXPORT xstrview xl_jieba_tag_text_view(void *items, size_t index)
{
    const auto &text = (*static_cast<const Tagged *>(items))[index].first;
    return {text.data(), text.size()};
}

XL_EXPORT xstrview xl_jieba_tag_name_view(void *handle, size_t index)
{
    auto tags = static_cast<const Tagged *>(handle);
    const auto &value = (*tags)[index].second;
    return {value.data(), value.size()};
}

XL_EXPORT const char *xl_jieba_tag_name(const Tagged *tags, size_t index) { return (*tags)[index].second.c_str(); }

XL_EXPORT void *xl_jieba_lookup_tag_view(void *handle, xstrview text)
{
    auto jieba = static_cast<const JiebaHandle *>(handle);
    return read_result<std::string>([&](std::string &tag) { tag = (*jieba)->LookupTag(counted_text(text)); });
}

XL_EXPORT std::string *xl_jieba_lookup_tag(const JiebaHandle *jieba, const char *text)
{
    return static_cast<std::string *>(xl_jieba_lookup_tag_view(legacy_handle(jieba), legacy_text(text)));
}

XL_EXPORT xstrview xl_jieba_string_data_view(void *handle)
{
    auto text = static_cast<const std::string *>(handle);
    const auto &value = *text;
    return {value.data(), value.size()};
}

XL_EXPORT const char *xl_jieba_string_data(const std::string *text) { return text->c_str(); }
XL_EXPORT void xl_jieba_string_free(std::string *text) { delete text; }

XL_EXPORT void *xl_jieba_extract_view(void *handle, xstrview text, size_t limit)
{
    auto jieba = static_cast<const JiebaHandle *>(handle);
    return read_result<Keywords>([&](Keywords &items) { (*jieba)->extractor.Extract(counted_text(text), items, limit); });
}

XL_EXPORT Keywords *xl_jieba_extract(const JiebaHandle *jieba, const char *text, size_t limit)
{
    return static_cast<Keywords *>(xl_jieba_extract_view(legacy_handle(jieba), legacy_text(text), limit));
}

XL_EXPORT void xl_jieba_keywords_free(Keywords *words) { delete words; }
XL_EXPORT size_t xl_jieba_keywords_count(const Keywords *words) { return words->size(); }
XL_EXPORT const char *xl_jieba_keyword(const Keywords *words, size_t index) { return (*words)[index].word.c_str(); }
XL_EXPORT xstrview xl_jieba_keyword_view(void *items, size_t index)
{
    const auto &text = (*static_cast<const Keywords *>(items))[index].word;
    return {text.data(), text.size()};
}

XL_EXPORT double xl_jieba_keyword_weight(const Keywords *words, size_t index) { return (*words)[index].weight; }
XL_EXPORT size_t xl_jieba_keyword_count(const Keywords *words, size_t index) { return (*words)[index].offsets.size(); }
XL_EXPORT size_t xl_jieba_keyword_offset(const Keywords *words, size_t index, size_t occurrence)
{
    return (*words)[index].offsets[occurrence];
}

XL_EXPORT int xl_jieba_find_view(void *handle, xstrview word_view)
{
    auto jieba = static_cast<JiebaHandle *>(handle);
    return change_dictionary([&] { return (*jieba)->Find(counted_text(word_view)); });
}

XL_EXPORT int xl_jieba_find(JiebaHandle *jieba, const char *word)
{
    return xl_jieba_find_view(legacy_handle(jieba), legacy_text(word));
}

XL_EXPORT int xl_jieba_insert_view(void *handle, xstrview word_view, int frequency, xstrview tag_view)
{
    auto jieba = static_cast<JiebaHandle *>(handle);
    return change_dictionary([&] { return (*jieba)->InsertUserWord(counted_text(word_view), frequency, counted_text(tag_view)); });
}

XL_EXPORT int xl_jieba_insert(JiebaHandle *jieba, const char *word, int frequency, const char *tag)
{
    return xl_jieba_insert_view(legacy_handle(jieba), legacy_text(word), frequency, legacy_text(tag));
}

XL_EXPORT int xl_jieba_delete_view(void *handle, xstrview word_view, xstrview tag_view)
{
    auto jieba = static_cast<JiebaHandle *>(handle);
    return change_dictionary([&] { return (*jieba)->DeleteUserWord(counted_text(word_view), counted_text(tag_view)); });
}

XL_EXPORT int xl_jieba_delete(JiebaHandle *jieba, const char *word, const char *tag)
{
    return xl_jieba_delete_view(legacy_handle(jieba), legacy_text(word), legacy_text(tag));
}

XL_EXPORT int xl_jieba_load_user_dict(JiebaHandle *jieba, const char *path)
{
    return change_dictionary([&] {
        (*jieba)->LoadUserDict(path);
        return 1;
    });
}

template <class Container, class Owner>
static int load_entries(Owner *owner, const char *const *words, int count)
{
    return change_dictionary([&] {
        if (count < 0 || (count && !words)) return -1;
        if (!count) return 1;
        Container entries(words, words + count);
        owner->LoadUserDict(entries);
        return 1;
    });
}

XL_EXPORT int xl_jieba_load_words(void *handle, const char *const *words, int count)
{
    return load_entries<std::vector<std::string>>(static_cast<JiebaHandle *>(handle)->get(), words, count);
}

XL_EXPORT int xl_jieba_load_set(void *handle, const char *const *words, int count)
{
    return load_entries<std::set<std::string>>(static_cast<JiebaHandle *>(handle)->get(), words, count);
}

static bool valid_separators(const std::string &symbols)
{
    cppjieba::RuneStrArray runes;
    if (!cppjieba::DecodeUTF8RunesInString(symbols, runes)) return false;
    std::unordered_set<cppjieba::Rune> unique;
    for (const auto &character : runes)
        if (!unique.insert(character.rune).second) return false;
    return true;
}

XL_EXPORT int xl_jieba_reset_separators_view(void *handle, xstrview symbols_view)
{
    auto jieba = static_cast<JiebaHandle *>(handle);
    return change_dictionary([&] {
        auto symbols = counted_text(symbols_view);
        if (!valid_separators(symbols)) return 0;
        (*jieba)->ResetSeparators(symbols);
        return 1;
    });
}

XL_EXPORT int xl_jieba_reset_separators(JiebaHandle *jieba, const char *symbols)
{
    return xl_jieba_reset_separators_view(legacy_handle(jieba), legacy_text(symbols));
}

XL_EXPORT double xl_jieba_start_prob(const JiebaHandle *jieba, int state)
{
    return (*jieba)->GetHMMModel()->startProb[state];
}

XL_EXPORT double xl_jieba_trans_prob(const JiebaHandle *jieba, int from, int to)
{
    return (*jieba)->GetHMMModel()->transProb[from][to];
}

XL_EXPORT double xl_jieba_emit_prob(const JiebaHandle *jieba, int state, uint32_t scalar, double fallback)
{
    const auto *model = (*jieba)->GetHMMModel();
    return model->GetEmitProb(model->emitProbVec[state], scalar, fallback);
}

#include "jieba_dictionary.inc"
#include "jieba_model.inc"
#include "jieba_input.inc"
#include "jieba_segments.inc"
// The SDK writes diagnostic text, including counted strings and the
// default stream precision. Surface allocation or formatting errors.
template<class T>
static void stream_record(std::string &output, const T &value)
{
    std::ostringstream stream;
    stream.exceptions(std::ios::badbit | std::ios::failbit);
    stream.imbue(std::locale::classic());
    stream << value;
    output = stream.str();
}

XL_EXPORT void *xl_jieba_debug_word(xstrview text, unsigned int offset)
{
    return read_result<std::string>([&](std::string &out) {
        stream_record(out, cppjieba::Word(counted_text(text), offset, 0, 0));
    });
}

XL_EXPORT void *xl_jieba_debug_rune(unsigned int scalar, unsigned int offset, unsigned int length)
{
    return read_result<std::string>([&](std::string &out) {
        stream_record(out, cppjieba::RuneStr(scalar, offset, length));
    });
}

XL_EXPORT void *xl_jieba_debug_keyword(xstrview text, double weight, int rank, const size_t *offsets, int count)
{
    if (count < 0 || (count && !offsets)) return nullptr;
    return read_result<std::string>([&](std::string &out) {
        auto format = [&](auto &item) {
            item.word = counted_text(text);
            item.weight = weight;
            if (count) item.offsets.assign(offsets, offsets + count);
            stream_record(out, item);
        };
        if (rank) {
            cppjieba::TextRankExtractor::Word item;
            format(item);
        } else {
            cppjieba::KeywordExtractor::Word item;
            format(item);
        }
    });
}

#include "jieba_unicode.inc"
#include "jieba_trie.inc"

XL_EXPORT void *xl_jieba_text_rank_extract_view(void *handle, xstrview text, size_t limit, size_t span, size_t rounds)
{
    auto ranker = static_cast<const Ranker *>(handle);
    return read_result<Keywords>([&](Keywords &result) {
        std::vector<cppjieba::TextRankExtractor::Word> words;
        ranker->engine->Extract(counted_text(text), words, limit, span, rounds);
        result.reserve(words.size());
        for (auto &word : words)
            result.push_back({std::move(word.word), std::move(word.offsets), word.weight});
    });
}

XL_EXPORT Keywords *xl_jieba_text_rank_extract(const Ranker *ranker, const char *text, size_t limit, size_t span, size_t rounds)
{
    return static_cast<Keywords *>(xl_jieba_text_rank_extract_view(legacy_handle(ranker), legacy_text(text), limit, span, rounds));
}
