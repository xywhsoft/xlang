#include <unicode/ubidi.h>
#include <unicode/ubrk.h>
#include <unicode/ucal.h>
#include <unicode/ucol.h>
#include <unicode/udat.h>
#include <unicode/uloc.h>
#include <unicode/unorm2.h>
#include <unicode/unum.h>
#include <unicode/uscript.h>
#include <unicode/usearch.h>
#include <unicode/ustring.h>
#include <unicode/utf16.h>

#include <climits>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "xl_icu.h"

namespace {
struct Piece { int start, end, status; };

struct Result {
    std::string text;
    std::vector<Piece> pieces;
    std::unique_ptr<UCollator, decltype(&ucol_close)> collator{nullptr, ucol_close};
    const char *error = "";
};

void check(UErrorCode status) {
    if (U_FAILURE(status)) throw status;
}

template<class Action> Result *make_result(Action action) {
    try {
        auto value = std::make_unique<Result>();
        try {
            action(*value);
        } catch (UErrorCode status) {
            value->error = u_errorName(status);
        }
        return value.release();
    } catch (...) { return nullptr; }
}

template<class F> std::u16string write16(F fill) {
    UErrorCode status = U_ZERO_ERROR;
    UChar small[256];
    int32_t n = fill(small, 256, &status);
    if (status != U_BUFFER_OVERFLOW_ERROR) {
        check(status);
        return std::u16string(small, n);
    }
    if (n <= 0 || n >= INT_MAX) throw U_INDEX_OUTOFBOUNDS_ERROR;
    status = U_ZERO_ERROR;
    std::u16string text(static_cast<size_t>(n), 0);
    int32_t written = fill(text.data(), n, &status);
    check(status);
    if (written != n) throw U_INTERNAL_PROGRAM_ERROR;
    return text;
}

std::u16string utf16(xstrview input) {
    if (input.Size > INT_MAX) throw U_INDEX_OUTOFBOUNDS_ERROR;
    return write16([&](UChar *out, int32_t capacity, UErrorCode *status) {
        int32_t count = 0;
        u_strFromUTF8(out, capacity, &count, input.Data ? input.Data : "",
                      static_cast<int32_t>(input.Size), status);
        return count;
    });
}

std::u16string utf16(const char *s) { return utf16({s, std::strlen(s)}); }

std::string utf8(const std::u16string &input) {
    UErrorCode status = U_ZERO_ERROR;
    int32_t n = 0;
    int32_t size = static_cast<int32_t>(input.size());
    u_strToUTF8(nullptr, 0, &n, input.data(), size, &status);
    if (status != U_BUFFER_OVERFLOW_ERROR) check(status);
    if (!n) return {};
    status = U_ZERO_ERROR;
    std::string output(n, '\0');
    u_strToUTF8(output.data(), n, nullptr, input.data(), size, &status);
    check(status);
    return output;
}

std::string locale_id(const char *tag) {
    if (!*tag || std::strlen(tag) > 255) throw U_ILLEGAL_ARGUMENT_ERROR;
    UErrorCode status = U_ZERO_ERROR;
    char id[512];
    int32_t parsed = 0;
    int32_t n = uloc_forLanguageTag(tag, id, 512, &parsed, &status);
    check(status);
    if (parsed != static_cast<int32_t>(std::strlen(tag)) || n >= 512) throw U_ILLEGAL_ARGUMENT_ERROR;
    return std::string(id, n);
}

// ICU's boundaries are UTF-16 code-unit positions. Map only scalar boundaries
// to UTF-8 byte indices, including the position just after the last scalar.
std::vector<int> byte_offsets(const std::u16string &text) {
    std::vector<int> offsets(text.size() + 1, -1);
    int32_t bytes = 0;
    int32_t i = 0;
    const auto length = static_cast<int32_t>(text.size());
    while (i < length) {
        offsets[i] = bytes;
        UChar32 cp;
        U16_NEXT(text.data(), i, length, cp);
        bytes += U8_LENGTH(cp);
    }
    offsets[length] = bytes;
    return offsets;
}
} // namespace

const char *xl_icu_version() {
    static const auto version = [] {
        UVersionInfo data{};
        char text[U_MAX_VERSION_STRING_LENGTH];
        u_getVersion(data);
        u_versionToString(data, text);
        return std::string(text);
    }();
    return version.c_str();
}

const char *xl_icu_script(int codepoint) {
    UErrorCode status = U_ZERO_ERROR;
    auto script = uscript_getScript(codepoint, &status);
    return U_FAILURE(status) ? "Zzzz" : uscript_getShortName(script);
}

void *xl_icu_transform(xstrview input, int mode, const char *locale) {
    return make_result([&](Result &r) {
        auto source = utf16(input);
        int32_t n = static_cast<int32_t>(source.size());
        auto loc = locale_id(locale);
        UErrorCode status = U_ZERO_ERROR;
        const UNormalizer2 *norm = nullptr;
        switch (mode) {
            case 0: norm = unorm2_getNFCInstance(&status); break;
            case 1: norm = unorm2_getNFDInstance(&status); break;
            case 2: norm = unorm2_getNFKCInstance(&status); break;
            case 3: norm = unorm2_getNFKDInstance(&status); break;
            case 4: norm = unorm2_getNFKCCasefoldInstance(&status); break;
        }
        check(status);
        r.text = utf8(write16([&](UChar *out, int32_t cap, UErrorCode *error) {
            if (norm) return unorm2_normalize(norm, source.data(), n, out, cap, error);
            if (mode == 5) return u_strToLower(out, cap, source.data(), n, loc.c_str(), error);
            if (mode == 6) return u_strToUpper(out, cap, source.data(), n, loc.c_str(), error);
            return u_strFoldCase(out, cap, source.data(), n, U_FOLD_CASE_DEFAULT, error);
        }));
    });
}

void *xl_icu_segments(xstrview input, int kind, const char *locale, int base) {
    return make_result([&](Result &r) {
        auto source = utf16(input);
        int32_t n = static_cast<int32_t>(source.size());
        auto loc = locale_id(locale);
        if (n == 0) return;
        auto offsets = byte_offsets(source);
        r.text.assign(input.Data, input.Size);
        auto append = [&](int32_t start, int32_t end, int value) {
            if (start < 0 || start >= end || end > n || offsets[start] < 0 || offsets[end] < 0)
                throw U_INTERNAL_PROGRAM_ERROR;
            r.pieces.push_back({offsets[start], offsets[end], value});
        };
        UErrorCode status = U_ZERO_ERROR;
        if (kind == 4) {
            std::unique_ptr<UBiDi, decltype(&ubidi_close)> bidi(ubidi_open(), ubidi_close);
            if (!bidi) throw U_MEMORY_ALLOCATION_ERROR;
            UBiDiLevel paragraph = base < 0 ? UBIDI_DEFAULT_LTR : static_cast<UBiDiLevel>(base);
            ubidi_setPara(bidi.get(), source.data(), n, paragraph, nullptr, &status);
            check(status);
            if (ubidi_countParagraphs(bidi.get()) > 1) throw U_ILLEGAL_ARGUMENT_ERROR;
            int32_t runs = ubidi_countRuns(bidi.get(), &status);
            check(status);
            for (int32_t i = 0; i < runs; ++i) {
                int32_t start, length;
                ubidi_getVisualRun(bidi.get(), i, &start, &length);
                append(start, start + length, ubidi_getLevelAt(bidi.get(), start));
            }
            return;
        }
        std::unique_ptr<UBreakIterator, decltype(&ubrk_close)> iterator(
            ubrk_open(static_cast<UBreakIteratorType>(kind), loc.c_str(), source.data(), n, &status), ubrk_close);
        check(status);
        int32_t start = ubrk_first(iterator.get());
        for (int32_t end = ubrk_next(iterator.get()); end != UBRK_DONE; end = ubrk_next(iterator.get())) {
            append(start, end, ubrk_getRuleStatus(iterator.get()));
            start = end;
        }
    });
}

void *xl_icu_collator(const char *locale, int strength, int numeric) {
    return make_result([&](Result &r) {
        auto loc = locale_id(locale);
        UErrorCode status = U_ZERO_ERROR;
        r.collator.reset(ucol_open(loc.c_str(), &status));
        check(status);
        ucol_setStrength(r.collator.get(), strength == 4 ? UCOL_IDENTICAL : static_cast<UCollationStrength>(strength));
        ucol_setAttribute(r.collator.get(), UCOL_NUMERIC_COLLATION, numeric ? UCOL_ON : UCOL_OFF, &status);
        ucol_setAttribute(r.collator.get(), UCOL_NORMALIZATION_MODE, UCOL_ON, &status);
        check(status);
    });
}

int xl_icu_compare(void *collator, xstrview left, xstrview right) {
    if (left.Size > INT_MAX || right.Size > INT_MAX) return 2;
    auto *coll = static_cast<Result *>(collator)->collator.get();
    UErrorCode status = U_ZERO_ERROR;
    auto result = ucol_strcollUTF8(coll, left.Data ? left.Data : "", static_cast<int32_t>(left.Size),
                                   right.Data ? right.Data : "", static_cast<int32_t>(right.Size), &status);
    return U_FAILURE(status) ? 2 : static_cast<int>(result);
}

void *xl_icu_key(void *collator, xstrview input) {
    return make_result([&](Result &r) {
        auto source = utf16(input);
        auto *coll = static_cast<Result *>(collator)->collator.get();
        int32_t n = static_cast<int32_t>(source.size());
        int32_t size = ucol_getSortKey(coll, source.data(), n, nullptr, 0);
        if (size <= 0) throw U_INTERNAL_PROGRAM_ERROR;
        r.text.resize(size);
        if (ucol_getSortKey(coll, source.data(), n, reinterpret_cast<uint8_t *>(r.text.data()), size) != size)
            throw U_INTERNAL_PROGRAM_ERROR;
        r.text.pop_back();
    });
}

void *xl_icu_find(void *collator, xstrview input, xstrview pattern, int overlap, int limit) {
    return make_result([&](Result &r) {
        if (!collator || limit < 0) throw U_ILLEGAL_ARGUMENT_ERROR;
        auto *coll = static_cast<Result *>(collator)->collator.get();
        if (!coll) throw U_ILLEGAL_ARGUMENT_ERROR;
        UErrorCode status = U_ZERO_ERROR;
        auto numeric = ucol_getAttribute(coll, UCOL_NUMERIC_COLLATION, &status);
        check(status);
        if (numeric == UCOL_ON) throw U_UNSUPPORTED_ERROR;

        auto needle = utf16(pattern);
        int32_t length = static_cast<int32_t>(needle.size());
        // Reject zero-width searches, including patterns ignored at this strength.
        if (!length || ucol_strcoll(coll, needle.data(), length, u"", 0) == UCOL_EQUAL)
            throw U_ILLEGAL_ARGUMENT_ERROR;
        auto source = utf16(input);
        if (source.empty()) return;
        const int32_t n = static_cast<int32_t>(source.size());
        std::unique_ptr<UStringSearch, decltype(&usearch_close)> search(
            usearch_openFromCollator(needle.data(), length, source.data(), n, coll, nullptr, &status),
            usearch_close);
        check(status);
        auto offsets = byte_offsets(source);
        int32_t previous = -1;
        while (!limit || r.pieces.size() < static_cast<size_t>(limit)) {
            int32_t start = usearch_next(search.get(), &status);
            check(status);
            if (start == USEARCH_DONE) break;
            int32_t count = usearch_getMatchedLength(search.get());
            if (start <= previous || start >= n || count <= 0 || count > n - start ||
                offsets[start] < 0 || offsets[start + count] < 0) throw U_INTERNAL_PROGRAM_ERROR;
            r.pieces.push_back({offsets[start], offsets[start + count], 0});
            previous = start;
            if (overlap && count > 1) {
                // A one-code-unit step can land inside a surrogate pair. ICU
                // may then return the previous match again. Advance one scalar.
                int32_t next = start;
                U16_FWD_1(source.data(), next, n);
                usearch_setOffset(search.get(), next, &status);
                check(status);
            }
        }
        if (!r.pieces.empty()) r.text.assign(input.Data, input.Size);
    });
}

void *xl_icu_number(double value, long long exact, int integral, int style, const char *locale, const char *currency) {
    return make_result([&](Result &r) {
        constexpr UNumberFormatStyle styles[] = {UNUM_DECIMAL, UNUM_CURRENCY, UNUM_PERCENT, UNUM_SCIENTIFIC,
                                                 UNUM_SPELLOUT, UNUM_ORDINAL, UNUM_DECIMAL_COMPACT_SHORT};
        if (style < 0 || style > 6) throw U_ILLEGAL_ARGUMENT_ERROR;
        auto loc = locale_id(locale);
        UErrorCode status = U_ZERO_ERROR;
        std::unique_ptr<UNumberFormat, decltype(&unum_close)> formatter(
            unum_open(styles[style], nullptr, 0, loc.c_str(), nullptr, &status), unum_close);
        check(status);
        if (*currency) {
            if (style != 1 || std::strlen(currency) != 3) throw U_ILLEGAL_ARGUMENT_ERROR;
            for (const char *p = currency; *p; ++p)
                if (*p < 'A' || *p > 'Z') throw U_ILLEGAL_ARGUMENT_ERROR;
            auto code = utf16(currency);
            unum_setTextAttribute(formatter.get(), UNUM_CURRENCY_CODE, code.data(), 3, &status);
            check(status);
        }
        r.text = utf8(write16([&](UChar *out, int32_t cap, UErrorCode *error) {
            if (integral) return unum_formatInt64(formatter.get(), exact, out, cap, nullptr, error);
            return unum_formatDouble(formatter.get(), value, out, cap, nullptr, error);
        }));
    });
}

void *xl_icu_date(long long millis, const char *pattern, const char *locale, const char *zone) {
    return make_result([&](Result &r) {
        auto loc = locale_id(locale);
        auto fmt = utf16(pattern);
        auto tz = utf16(zone);
        UChar canonical[256];
        UBool system = false;
        UErrorCode status = U_ZERO_ERROR;
        int32_t zone_size = static_cast<int32_t>(tz.size());
        ucal_getCanonicalTimeZoneID(tz.data(), zone_size, canonical, 256, &system, &status);
        check(status);
        if (!system) throw U_ILLEGAL_ARGUMENT_ERROR;
        std::unique_ptr<UDateFormat, decltype(&udat_close)> formatter(
            udat_open(UDAT_PATTERN, UDAT_PATTERN, loc.c_str(), tz.data(), zone_size, fmt.data(),
                      static_cast<int32_t>(fmt.size()), &status), udat_close);
        check(status);
        r.text = utf8(write16([&](UChar *out, int32_t cap, UErrorCode *error) {
            return udat_format(formatter.get(), static_cast<UDate>(millis), out, cap, nullptr, error);
        }));
    });
}

void xl_icu_close(void *result) { delete static_cast<Result *>(result); }
const char *xl_icu_error(void *result) { return static_cast<Result *>(result)->error; }
int xl_icu_count(void *result) { return static_cast<int>(static_cast<Result *>(result)->pieces.size()); }

xstrview xl_icu_text(void *result) {
    const auto &s = static_cast<Result *>(result)->text;
    return {s.data(), s.size()};
}

xbytesview xl_icu_data(void *result) {
    const auto &s = static_cast<Result *>(result)->text;
    return {reinterpret_cast<const unsigned char *>(s.data()), s.size()};
}

int xl_icu_range(void *result, int index, int *start, int *end) {
    const auto &pieces = static_cast<Result *>(result)->pieces;
    if (index < 0 || static_cast<size_t>(index) >= pieces.size()) return -1;
    const auto &piece = pieces[index];
    *start = piece.start;
    *end = piece.end;
    return piece.status;
}

xstrview xl_icu_piece(void *result, int index) {
    const auto &r = *static_cast<Result *>(result);
    if (index < 0 || static_cast<size_t>(index) >= r.pieces.size()) return {"", 0};
    const auto &p = r.pieces[index];
    return {r.text.data() + p.start, static_cast<size_t>(p.end - p.start)};
}
