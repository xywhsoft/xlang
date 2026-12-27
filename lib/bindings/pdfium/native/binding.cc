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
        result->bytes.reserve(size_t(count) * 2);
        for (int i = 0; i < count; ++i) {
            const unsigned int cp = FPDFText_GetUnicode(text.value, i);
            if (cp > 0x10ffff || cp == 0) result->unit(0xfffd);
            else if (cp <= 0xffff) result->unit(cp);
            else {
                result->unit(0xd800 + ((cp - 0x10000) >> 10));
                result->unit(0xdc00 + ((cp - 0x10000) & 1023));
            }
        }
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
