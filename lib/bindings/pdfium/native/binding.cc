#include <fpdfview.h>
#include <fpdf_text.h>
#include <cmath>
#include <cstdint>
#include <memory>
#include <mutex>
#include <vector>

#include "xl_pdfium.h"

namespace {
// PDFium requires serialization even when two calls operate on different documents.
std::mutex api;
size_t documents = 0;
constexpr size_t bmp_header = 54;
// The standard 54-byte BMP header would place PDFium's 32-bit pixels at
// an unaligned address. Keep two private bytes before the exported file.
constexpr size_t prefix = 2;

struct Session {
    Session() { if (documents++ == 0) FPDF_InitLibrary(); }
    ~Session() { if (--documents == 0) FPDF_DestroyLibrary(); }
};

struct Page {
    FPDF_PAGE value;
    ~Page() { if (value) FPDF_ClosePage(value); }
};

struct Text {
    FPDF_TEXTPAGE value;
    ~Text() { if (value) FPDFText_ClosePage(value); }
};

struct Bitmap {
    FPDF_BITMAP value;
    ~Bitmap() { if (value) FPDFBitmap_Destroy(value); }
};

void put32(unsigned char *dst, uint32_t value) {
    for (int i = 0; i < 4; ++i) dst[i] = static_cast<unsigned char>(value >> (8 * i));
}
} // namespace

struct xl_pdf_doc {
    Session session;
    std::vector<char> bytes;
    FPDF_DOCUMENT value = nullptr;
    int count = 0;
    ~xl_pdf_doc() { if (value) FPDF_CloseDocument(value); }
    bool valid(int index) const { return index >= 0 && index < count; }
};

struct xl_pdf_data {
    int width = 0, height = 0;
    std::vector<unsigned char> bytes;

    void unit(unsigned int c) {
        bytes.push_back(static_cast<unsigned char>(c));
        bytes.push_back(static_cast<unsigned char>(c >> 8));
    }
};

xl_pdf_doc *xl_pdf_open(const char *data, size_t size, const char *password) {
    if (!size || size > 256u * 1024 * 1024) return nullptr;
    try {
        std::lock_guard<std::mutex> guard(api);
        auto doc = std::make_unique<xl_pdf_doc>();
        // FPDF_LoadMemDocument64 borrows this storage for the entire document lifetime.
        doc->bytes.assign(data, data + size);
        doc->value = FPDF_LoadMemDocument64(doc->bytes.data(), size, *password ? password : nullptr);
        if (!doc->value) return nullptr;
        doc->count = FPDF_GetPageCount(doc->value);
        if (doc->count < 1) return nullptr;
        return doc.release();
    } catch (...) { return nullptr; }
}

void xl_pdf_close(xl_pdf_doc *doc) {
    std::lock_guard<std::mutex> guard(api);
    delete doc;
}

int xl_pdf_count(xl_pdf_doc *doc) { return doc->count; }

double xl_pdf_extent(xl_pdf_doc *doc, int page, int height) {
    std::lock_guard<std::mutex> guard(api);
    FS_SIZEF size{};
    if (!doc->valid(page) || !FPDF_GetPageSizeByIndexF(doc->value, page, &size)) return 0;
    const double result = height ? size.height : size.width;
    return std::isfinite(result) && result > 0 ? result : 0;
}

static void copy_text(xl_pdf_data &result, FPDF_TEXTPAGE text, int start, int count) {
    result.bytes.reserve(size_t(count) * 2);
    for (int i = 0; i < count; ++i) {
        const unsigned int cp = FPDFText_GetUnicode(text, start + i);
        if (cp > 0x10ffff || cp == 0) result.unit(0xfffd);
        else if (cp <= 0xffff) result.unit(cp);
        else {
            result.unit(0xd800 + ((cp - 0x10000) >> 10));
            result.unit(0xdc00 + ((cp - 0x10000) & 1023));
        }
    }
}

xl_pdf_data *xl_pdf_text(xl_pdf_doc *doc, int index) {
    try {
        std::lock_guard<std::mutex> guard(api);
        if (!doc->valid(index)) return nullptr;
        Page page{FPDF_LoadPage(doc->value, index)};
        if (!page.value) return nullptr;
        Text text{FPDFText_LoadPage(page.value)};
        if (!text.value) return nullptr;
        const int count = FPDFText_CountChars(text.value);
        if (count < 0 || count > 4 * 1024 * 1024) return nullptr;
        auto result = std::make_unique<xl_pdf_data>();
        copy_text(*result, text.value, 0, count);
        return result.release();
    } catch (...) { return nullptr; }
}

xl_pdf_data *xl_pdf_render(xl_pdf_doc *doc, int index, int dpi, int annotations, int gray) {
    try {
        std::lock_guard<std::mutex> guard(api);
        if (!doc->valid(index) || dpi < 1 || dpi > 2400) return nullptr;
        Page page{FPDF_LoadPage(doc->value, index)};
        if (!page.value) return nullptr;
        const double w = std::ceil(double(FPDF_GetPageWidthF(page.value)) * dpi / 72.0);
        const double h = std::ceil(double(FPDF_GetPageHeightF(page.value)) * dpi / 72.0);
        if (!(w >= 1 && h >= 1 && w <= 16384 && h <= 16384 && w * h <= 16777216)) return nullptr;
        auto image = std::make_unique<xl_pdf_data>();
        const int width = image->width = int(w);
        const int height = image->height = int(h);
        const int size = width * height * 4;
        image->bytes.resize(prefix + bmp_header + size);
        auto *p = image->bytes.data() + prefix;
        // A negative DIB height means top-down rows. No vertical flip or row padding.
        p[0] = 'B';
        p[1] = 'M';
        put32(p + 2, uint32_t(bmp_header + size));
        put32(p + 10, bmp_header);
        put32(p + 14, 40);
        put32(p + 18, width);
        put32(p + 22, uint32_t(-height));
        p[26] = 1;
        p[28] = 32;
        put32(p + 34, size);
        put32(p + 38, (dpi * 10000 + 127) / 254);
        put32(p + 42, (dpi * 10000 + 127) / 254);
        Bitmap bitmap{FPDFBitmap_CreateEx(width, height, FPDFBitmap_BGRA, p + bmp_header, width * 4)};
        if (!bitmap.value || !FPDFBitmap_FillRect(bitmap.value, 0, 0, width, height, 0xffffffff)) return nullptr;
        const int flags = (annotations ? FPDF_ANNOT : 0) | (gray ? FPDF_GRAYSCALE : 0);
        FPDF_RenderPageBitmap(bitmap.value, page.value, 0, 0, width, height, 0, flags);
        return image.release();
    } catch (...) { return nullptr; }
}

int xl_pdf_dim(xl_pdf_data *data, int height) { return height ? data->height : data->width; }

xbytesview xl_pdf_bytes(xl_pdf_data *data, int raw) {
    static constexpr unsigned char empty = 0;
    if (data->bytes.empty()) return {&empty, 0};
    const size_t offset = data->width ? prefix + (raw ? bmp_header : 0) : 0;
    return {data->bytes.data() + offset, data->bytes.size() - offset};
}

void xl_pdf_release(xl_pdf_data *data) { delete data; }

namespace {
struct Search {
    FPDF_SCHHANDLE value;
    ~Search() { if (value) FPDFText_FindClose(value); }
};

struct Box {
    double left, top, right, bottom;
};

struct Match {
    int start, length;
    xl_pdf_data text;
    std::vector<Box> boxes;
};
} // namespace

struct xl_pdf_matches {
    std::vector<Match> items;
    bool overflow = false;
    bool valid(int index) const { return index >= 0 && size_t(index) < items.size(); }
};

xl_pdf_matches *xl_pdf_search(xl_pdf_doc *doc, int index, const char *term, size_t size, int flags, int limit) {
    if (!doc->valid(index) || !size || size % 2 || size > 65536 || limit < 1 || limit > 10000)
        return nullptr;
    try {
        std::vector<FPDF_WCHAR> query(size / 2 + 1, 0);
        for (size_t i = 0; i < size; i += 2) {
            auto unit = uint8_t(term[i]) | (uint8_t(term[i+1]) << 8);
            if (!unit) return nullptr;
            query[i / 2] = static_cast<FPDF_WCHAR>(unit);
        }
        std::lock_guard<std::mutex> guard(api);
        Page page{FPDF_LoadPage(doc->value, index)};
        if (!page.value) return nullptr;
        Text text{FPDFText_LoadPage(page.value)};
        if (!text.value) return nullptr;
        const int count = FPDFText_CountChars(text.value);
        if (count < 0 || count > 4 * 1024 * 1024) return nullptr;
        auto matches = std::make_unique<xl_pdf_matches>();
        if (!count) return matches.release();
        Search search{FPDFText_FindStart(text.value, query.data(), flags, 0)};
        if (!search.value) return nullptr;
        int total_boxes = 0;
        while (FPDFText_FindNext(search.value)) {
            const int start = FPDFText_GetSchResultIndex(search.value);
            const int length = FPDFText_GetSchCount(search.value);
            if (start < 0 || length < 1 || start > count - length) return nullptr;
            if (matches->items.size() >= size_t(limit)) {
                matches->overflow = true;
                break;
            }
            // PDFium's rectangle cache belongs to this text page and changes
            // on the next CountRects call. Copy it before advancing the search.
            const int n = FPDFText_CountRects(text.value, start, length);
            if (n < 0) return nullptr;
            if (n > 100000 - total_boxes) {
                matches->overflow = true;
                break;
            }
            total_boxes += n;
            auto &match = matches->items.emplace_back();
            match.start = start;
            match.length = length;
            copy_text(match.text, text.value, start, length);
            match.boxes.resize(n);
            for (int i = 0; i < n; ++i) {
                auto &b = match.boxes[i];
                if (!FPDFText_GetRect(text.value, i, &b.left, &b.top, &b.right, &b.bottom)
                    || !std::isfinite(b.left) || !std::isfinite(b.top)
                    || !std::isfinite(b.right) || !std::isfinite(b.bottom)) return nullptr;
            }
        }
        return matches.release();
    } catch (...) { return nullptr; }
}

void xl_pdf_search_close(xl_pdf_matches *matches) { delete matches; }

int xl_pdf_search_count(xl_pdf_matches *matches) {
    return matches->overflow ? -1 : static_cast<int>(matches->items.size());
}

int xl_pdf_hit(xl_pdf_matches *matches, int index, int *start, int *length, int *boxes) {
    if (!matches->valid(index)) return 0;
    const auto &hit = matches->items[index];
    *start = hit.start;
    *length = hit.length;
    *boxes = static_cast<int>(hit.boxes.size());
    return 1;
}

xbytesview xl_pdf_hit_text(xl_pdf_matches *matches, int index) {
    if (!matches->valid(index)) return {nullptr, 0};
    return xl_pdf_bytes(&matches->items[index].text, 0);
}

int xl_pdf_hit_box(xl_pdf_matches *matches, int index, int box, double *left, double *top, double *right, double *bottom) {
    if (!matches->valid(index)) return 0;
    const auto &boxes = matches->items[index].boxes;
    if (box < 0 || size_t(box) >= boxes.size()) return 0;
    const auto &b = boxes[box];
    *left = b.left;
    *top = b.top;
    *right = b.right;
    *bottom = b.bottom;
    return 1;
}
