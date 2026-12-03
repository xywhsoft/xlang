#include <limonp/Logging.hpp>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

// CppJieba's file parsing uses fatal checks. Convert failures to a C API
// error while keeping the upstream headers and algorithm intact.
struct DictionaryError : std::runtime_error {
    DictionaryError() : std::runtime_error("Invalid CppJieba dictionary or model") {}
    template <class T> DictionaryError &operator<<(const T &) { return *this; }
};
#undef XCHECK
#define XCHECK(condition) if (!(condition)) throw DictionaryError()
#include <cppjieba/Jieba.hpp>
#undef XCHECK

#ifdef XL_SERVICE_BUILD_DLL
#define XL_EXPORT extern "C" __declspec(dllexport)
#else
#define XL_EXPORT extern "C" __attribute__((visibility("default")))
#endif

using Words = std::vector<cppjieba::Word>;

XL_EXPORT cppjieba::Jieba *xl_jieba_open(const char *directory)
{
    try {
        std::string prefix = std::string(directory) + '/';
        return new cppjieba::Jieba(prefix + "jieba.dict.utf8", prefix + "hmm_model.utf8",
                                  prefix + "user.dict.utf8", prefix + "idf.utf8",
                                  prefix + "stop_words.utf8");
    } catch (...) {
        return nullptr;
    }
}

XL_EXPORT void xl_jieba_close(cppjieba::Jieba *jieba) { delete jieba; }

XL_EXPORT Words *xl_jieba_cut(const cppjieba::Jieba *jieba, const char *text, int mode, int hmm)
{
    try {
        auto words = std::make_unique<Words>();
        if (mode == 0) jieba->Cut(text, *words, hmm != 0);
        else if (mode == 1) jieba->CutAll(text, *words);
        else jieba->CutForSearch(text, *words, hmm != 0);
        return words.release();
    } catch (...) {
        return nullptr;
    }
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
