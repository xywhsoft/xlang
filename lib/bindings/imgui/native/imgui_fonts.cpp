#include <imgui.h>
#include <imgui_internal.h>
#include <climits>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <new>

#ifdef XL_SERVICE_BUILD_DLL
#define XL_EXPORT extern "C" __declspec(dllexport)
#else
#define XL_EXPORT extern "C" __attribute__((visibility("default")))
#endif

// The C API doesn't expose the ImFontConfig constructor. Mirror the bundled
// ProggyClean defaults, including pixel snapping. The atlas owns every font.
XL_EXPORT unsigned int xl_imgui_prepare_font(int pixels)
{
    ImFontAtlas* atlas = ImGui::GetIO().Fonts;
    if (atlas->Locked || pixels < 8 || pixels > 64) return 0;
    // A new desktop context hasn't built its normal 13 px font yet.
    if (atlas->Fonts.empty() && !atlas->AddFontDefault()) return 0;
    ImFontConfig config;
    config.OversampleH = config.OversampleV = 1;
    config.PixelSnapH = true;
    config.SizePixels = static_cast<float>(pixels);
    std::snprintf(config.Name, sizeof(config.Name), "ProggyClean %dpx", pixels);
    ImFont* font = atlas->AddFontDefault(&config);
    return font ? font->FontId : 0;
}

// Only resolve a current member. A raw atlas Clear or RemoveFont invalidates
// IDs without leaving managed code holding pointers to destroyed ImFont data.
XL_EXPORT void* xl_imgui_find_font(unsigned int id, int pixels)
{
    for (ImFont* font : ImGui::GetIO().Fonts->Fonts)
        if (font->FontId == id && font->LegacySize == pixels)
            return font;
    return nullptr;
}

static uint32_t font_u32(const unsigned char* data)
{
    return (uint32_t(data[0]) << 24) | (uint32_t(data[1]) << 16) |
           (uint32_t(data[2]) << 8) | uint32_t(data[3]);
}

// This checks the selected directory, not individual glyphs. Tables in
// a collection use absolute file offsets even when several faces share them.
static bool has_font_directory(const unsigned char* data, size_t length, int face, bool collections)
{
    if (!data || length <= 100 || length > INT_MAX || face < 0) return false;
    size_t start = 0;
    if (!std::memcmp(data, "ttcf", 4)) {
        if (!collections) return false;
        uint32_t format = font_u32(data + 4);
        if (format != 0x00010000 && format != 0x00020000) return false;
        uint32_t faces = font_u32(data + 8);
        if (faces > (length - 12) / 4 || unsigned(face) >= faces) return false;
        start = font_u32(data + 12 + size_t(face) * 4);
        if (start < 12 + faces * 4 || start > length - 12) return false;
    } else if (face != 0) {
        return false;
    }
    const unsigned char* directory = data + start;
    uint32_t version = font_u32(directory);
    if (version != 0x00010000 && version != 0x74727565 && version != 0x4f54544f) return false;
    unsigned count = unsigned(directory[4]) * 256 + directory[5];
    if (count > (length - start - 12) / 16) return false;
    bool cmap = false, head = false, hhea = false, hmtx = false, maxp = false;
    bool glyf = false, loca = false, cff = false;
    for (unsigned i = 0; i < count; ++i) {
        const unsigned char* table = directory + 12 + i * 16;
        size_t offset = font_u32(table + 8), size = font_u32(table + 12);
        if (offset > length || size > length - offset) return false;
        if (!std::memcmp(table, "cmap", 4) && size >= 12) cmap = true;
        if (!std::memcmp(table, "head", 4) && size >= 54) head = true;
        if (!std::memcmp(table, "hhea", 4) && size >= 36) hhea = true;
        if (!std::memcmp(table, "hmtx", 4) && size >= 4) hmtx = true;
        if (!std::memcmp(table, "maxp", 4) && size >= 6) maxp = true;
        if (!std::memcmp(table, "glyf", 4)) glyf = true;
        if (!std::memcmp(table, "loca", 4) && size >= 4) loca = true;
        if (!std::memcmp(table, "CFF ", 4) && size >= 4) cff = true;
    }
    return cmap && head && hhea && hmtx && maxp && (cff || (glyf && loca));
}

// A zero id starts a new font. All other sources are attached before its
// first use. Dear ImGui 1.92.5 duplicates both borrowed arrays in AddFont.
static unsigned int attach_face(unsigned id, int pixels, int face, const int* ranges, int count,
                                const char* data, size_t length, bool collections)
{
    ImFontAtlas* atlas = ImGui::GetIO().Fonts;
    if (atlas->Locked || pixels < 8 || pixels > 64 || count < 0 || count > 64 ||
        (count % 2) || (count && !ranges) ||
        !has_font_directory(reinterpret_cast<const unsigned char*>(data), length, face, collections)) return 0;
    ImWchar exclude[65] = {};
    for (int i = 0; i < count; i += 2) {
        int first = ranges[i], last = ranges[i + 1];
        if (first < 1 || last > 0xffff || first > last || (first <= 0xdfff && last >= 0xd800))
            return 0;
        exclude[i] = ImWchar(first);
        exclude[i + 1] = ImWchar(last);
    }
    auto* target = id ? static_cast<ImFont*>(xl_imgui_find_font(id, pixels)) : nullptr;
    if (id && !target) return 0;
    if (atlas->Fonts.empty() && !atlas->AddFontDefault()) return 0;
    ImFontConfig config;
    config.FontNo = unsigned(face);
    config.MergeMode = target != nullptr;
    config.DstFont = target;
    config.GlyphExcludeRanges = count ? exclude : nullptr;
    config.FontDataOwnedByAtlas = false;
    ImFont* font = atlas->AddFontFromMemoryTTF(const_cast<char*>(data), int(length),
                                               float(pixels), &config);
    return font && (!target || target == font) ? font->FontId : 0;
}

XL_EXPORT unsigned int xl_imgui_attach_face(unsigned id, int pixels, int face,
                                            const int* ranges, int count, const char* data, size_t length)
{
    return attach_face(id, pixels, face, ranges, count, data, length, true);
}

XL_EXPORT unsigned int xl_imgui_load_font(const char* data, size_t length, int pixels)
{
    return attach_face(0, pixels, 0, nullptr, 0, data, length, false);
}

XL_EXPORT int xl_imgui_merge_font(unsigned int id, int pixels, const char* data, size_t length, int builtin)
{
    if (!id) return 0;
    if (!builtin) return attach_face(id, pixels, 0, nullptr, 0, data, length, false) == id;
    ImFontAtlas* atlas = ImGui::GetIO().Fonts;
    if (atlas->Locked || pixels < 8 || pixels > 64) return 0;
    auto* target = static_cast<ImFont*>(xl_imgui_find_font(id, pixels));
    if (!target) return 0;
    ImFontConfig config;
    config.MergeMode = true;
    config.DstFont = target;
    config.SizePixels = float(pixels);
    config.OversampleH = config.OversampleV = 1;
    config.PixelSnapH = true;
    return atlas->AddFontDefault(&config) == target;
}

// IsGlyphInFont checks unfiltered source coverage. Mirror the 1.92.5
// loader order and exclusions without baking a glyph or using fallback.
XL_EXPORT int xl_imgui_glyph_source(void* handle, unsigned short code)
{
    auto* font = static_cast<ImFont*>(handle);
    auto* atlas = font->OwnerAtlas;
    ImWchar c = ImWchar(font->RemapPairs.GetInt(code, code));
    for (int i = 0; i < font->Sources.Size; ++i) {
        ImFontConfig* src = font->Sources[i];
        bool skip = false;
        for (const ImWchar* p = src->GlyphExcludeRanges; p && *p; p += 2)
            if (p[0] <= c && c <= p[1]) { skip = true; break; }
        if (skip) continue;
        const ImFontLoader* loader = src->FontLoader ? src->FontLoader : atlas->FontLoader;
        if (loader && loader->FontSrcContainsGlyph && loader->FontSrcContainsGlyph(atlas, src, c))
            return i;
    }
    return -1;
}

// The generated C wrappers accept pointers to a constructed builder and vector.
// Keep both on the same side of the allocator boundary as the font atlas.
struct XlGlyphRanges {
    ImFontGlyphRangesBuilder builder;
    ImVector<ImWchar> result;
};

XL_EXPORT void* xl_imgui_ranges_new()
{
    static_assert(sizeof(ImWchar) == 2, "Unexpected Dear ImGui code point width");
    return new (std::nothrow) XlGlyphRanges;
}

XL_EXPORT void xl_imgui_ranges_delete(void* handle)
{
    delete static_cast<XlGlyphRanges*>(handle);
}

XL_EXPORT void* xl_imgui_ranges_builder(void* handle)
{
    return &static_cast<XlGlyphRanges*>(handle)->builder;
}

XL_EXPORT void xl_imgui_ranges_add(void* handle, unsigned short first, unsigned short last)
{
    ImWchar pair[] = {first, last, 0};
    static_cast<XlGlyphRanges*>(handle)->builder.AddRanges(pair);
}

XL_EXPORT int xl_imgui_ranges_build(void* handle)
{
    auto* ranges = static_cast<XlGlyphRanges*>(handle);
    ranges->result.resize(0);
    ranges->builder.BuildRanges(&ranges->result);
    return ranges->result.Size - 1; // Omit the native terminator in the counted array.
}

XL_EXPORT unsigned short xl_imgui_ranges_read(void* handle, int index)
{
    const auto& values = static_cast<XlGlyphRanges*>(handle)->result;
    return index >= 0 && index < values.Size ? values[index] : 0;
}
