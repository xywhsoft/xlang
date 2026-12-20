#include <imgui.h>
#include <climits>
#include <cstdint>
#include <cstring>
#include <cstdio>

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

// Catch accidental truncation before passing a trusted single-face SFNT to
// stb_truetype. This directory check cannot validate individual glyphs.
static bool has_font_directory(const unsigned char* data, size_t length)
{
    if (!data || length <= 100 || length > INT_MAX) return false;
    uint32_t version = font_u32(data);
    if (version != 0x00010000 && version != 0x74727565 && version != 0x4f54544f) return false;
    unsigned count = unsigned(data[4]) * 256 + data[5];
    if (count > (length - 12) / 16) return false;
    bool cmap = false, head = false, hhea = false, hmtx = false, maxp = false;
    bool glyf = false, loca = false, cff = false;
    for (unsigned i = 0; i < count; ++i) {
        const unsigned char* table = data + 12 + i * 16;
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

XL_EXPORT unsigned int xl_imgui_load_font(const char* data, size_t length, int pixels)
{
    ImFontAtlas* atlas = ImGui::GetIO().Fonts;
    if (atlas->Locked || pixels < 8 || pixels > 64 ||
        !has_font_directory(reinterpret_cast<const unsigned char*>(data), length)) return 0;
    if (atlas->Fonts.empty() && !atlas->AddFontDefault()) return 0;
    ImFontConfig config;
    // In 1.92.5 AddFont duplicates a borrowed buffer before initializing the
    // loader. Only the copy allocated by ImGui may outlive this call.
    config.FontDataOwnedByAtlas = false;
    ImFont* font = atlas->AddFontFromMemoryTTF(const_cast<char*>(data), int(length),
                                               float(pixels), &config);
    return font ? font->FontId : 0;
}

// Merge only while constructing a named font, before any glyphs are baked.
// DstFont keeps the choice explicit even with other fonts in the same atlas.
XL_EXPORT int xl_imgui_merge_font(unsigned int id, int pixels, const char* data, size_t length, int builtin)
{
    ImFontAtlas* atlas = ImGui::GetIO().Fonts;
    if (atlas->Locked || !id || pixels < 8 || pixels > 64) return 0;
    auto* target = static_cast<ImFont*>(xl_imgui_find_font(id, pixels));
    if (!target) return 0;
    ImFontConfig config;
    config.MergeMode = true;
    config.DstFont = target;
    config.SizePixels = float(pixels);
    if (builtin) {
        config.OversampleH = config.OversampleV = 1;
        config.PixelSnapH = true;
        return atlas->AddFontDefault(&config) == target;
    }
    if (!has_font_directory(reinterpret_cast<const unsigned char*>(data), length)) return 0;
    config.FontDataOwnedByAtlas = false;
    return atlas->AddFontFromMemoryTTF(const_cast<char*>(data), int(length),
                                       float(pixels), &config) == target;
}
