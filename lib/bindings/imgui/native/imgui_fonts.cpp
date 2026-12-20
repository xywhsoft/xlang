#include <imgui.h>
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
