#include <hb.h>
#include <hb-ot.h>

#include <climits>
#include <cmath>
#include <cstring>
#include <memory>
#include <vector>

#include "xl_harfbuzz.h"

namespace {
struct Font {
    unsigned faces = 0;
    hb_font_t *font = nullptr;
    hb_buffer_t *buffer = nullptr;
    const hb_glyph_info_t *infos = nullptr;
    const hb_glyph_position_t *positions = nullptr;
    unsigned count = 0;
    char script[5]{};

    ~Font() {
        if (buffer) hb_buffer_destroy(buffer);
        if (font) hb_font_destroy(font);
    }

    hb_face_t *face() const { return hb_font_get_face(font); }
};

bool letter(char c) {
    return ('A' <= c && c <= 'Z') || ('a' <= c && c <= 'z');
}

bool valid_tags(const char *script, const char *language) {
    if (*script) {
        if (std::strlen(script) != 4) return false;
        for (int i = 0; i < 4; ++i)
            if (!letter(script[i])) return false;
    }
    if (!*language || std::strlen(language) > 255) return false;
    unsigned part = 0;
    for (const char *p = language; *p; ++p) {
        if (*p == '-') {
            if (!part) return false;
            part = 0;
        } else {
            if (!letter(*p) && !('0' <= *p && *p <= '9')) return false;
            if (++part > 8) return false;
        }
    }
    return part != 0;
}

template<class Parse>
bool list(const char *text, Parse parse) {
    if (!*text) return true;
    while (true) {
        const char *end = std::strchr(text, ',');
        size_t length = end ? static_cast<size_t>(end - text) : std::strlen(text);
        if (!length || length > INT_MAX || !parse(text, static_cast<int>(length))) return false;
        if (!end) return true;
        text = end + 1;
    }
}
} // namespace

void *xl_hb_open(const char *data, size_t size, int index) {
    if (!data || size < 12 || size > INT_MAX || index < 0) return nullptr;
    try {
        auto f = std::make_unique<Font>();
        auto blob = hb_blob_create(data, static_cast<unsigned>(size), HB_MEMORY_MODE_DUPLICATE, nullptr, nullptr);
        f->faces = hb_face_count(blob);
        if (static_cast<unsigned>(index) < f->faces) {
            auto face = hb_face_create(blob, static_cast<unsigned>(index));
            if (hb_face_get_glyph_count(face)) f->font = hb_font_create(face);
            hb_face_destroy(face);
        }
        hb_blob_destroy(blob);
        if (!f->font || f->font == hb_font_get_empty()) return nullptr;
        hb_ot_font_set_funcs(f->font);
        f->buffer = hb_buffer_create();
        if (!hb_buffer_allocation_successful(f->buffer)) return nullptr;
        return f.release();
    } catch (...) { return nullptr; }
}

void xl_hb_close(void *font) { delete static_cast<Font *>(font); }

int xl_hb_info(void *font, int field) {
    auto &f = *static_cast<Font *>(font);
    switch (field) {
        case 0: return static_cast<int>(f.faces);
        case 1: return static_cast<int>(hb_face_get_upem(f.face()));
        case 2: return static_cast<int>(hb_face_get_glyph_count(f.face()));
        case 3: return static_cast<int>(hb_ot_var_get_axis_count(f.face()));
        default: return -1;
    }
}

void xl_hb_scale(void *font, int x, int y) {
    hb_font_set_scale(static_cast<Font *>(font)->font, x, y);
}

int xl_hb_variations(void *font, const char *axes) {
    auto &f = *static_cast<Font *>(font);
    try {
        std::vector<hb_variation_t> values;
        if (!list(axes, [&](const char *text, int size) {
            hb_variation_t axis{};
            hb_ot_var_axis_info_t info{};
            if (!hb_variation_from_string(text, size, &axis) || !std::isfinite(axis.value) ||
                !hb_ot_var_find_axis_info(f.face(), axis.tag, &info) ||
                axis.value < info.min_value || axis.value > info.max_value) return false;
            for (const auto &other : values) if (axis.tag == other.tag) return false;
            values.push_back(axis);
            return true;
        })) return 0;
        hb_font_set_variations(f.font, values.data(), static_cast<unsigned>(values.size()));
        return 1;
    } catch (...) { return -1; }
}

int xl_hb_nominal(void *font, int codepoint) {
    hb_codepoint_t id = 0;
    if (!hb_font_get_nominal_glyph(static_cast<Font *>(font)->font, codepoint, &id)) return 0;
    return static_cast<int>(id);
}

int xl_hb_extents(void *font, int glyph, int *left, int *top, int *width, int *height) {
    hb_glyph_extents_t box{};
    bool ok = hb_font_get_glyph_extents(static_cast<Font *>(font)->font, glyph, &box);
    *left = box.x_bearing;
    *top = box.y_bearing;
    *width = box.width;
    *height = box.height;
    return ok ? 1 : 0;
}

int xl_hb_shape(void *font, xstrview text, const char *direction, const char *script,
                const char *language, const char *features) {
    if (text.Size > INT_MAX || !valid_tags(script, language)) return -2;
    try {
        auto &f = *static_cast<Font *>(font);
        std::vector<hb_feature_t> options;
        if (!list(features, [&](const char *p, int size) {
            hb_feature_t feature{};
            if (!hb_feature_from_string(p, size, &feature)) return false;
            if (feature.end != HB_FEATURE_GLOBAL_END && feature.start > feature.end) return false;
            options.push_back(feature);
            return true;
        })) return -3;
        f.count = 0;
        hb_buffer_reset(f.buffer);
        hb_buffer_set_language(f.buffer, hb_language_from_string(language, -1));
        if (*direction) hb_buffer_set_direction(f.buffer, hb_direction_from_string(direction, -1));
        if (*script) hb_buffer_set_script(f.buffer, hb_script_from_string(script, -1));
        // UTF-8 byte offsets are retained as cluster identifiers, even in RTL runs.
        int length = static_cast<int>(text.Size);
        hb_buffer_add_utf8(f.buffer, text.Data ? text.Data : "", length, 0, length);
        hb_buffer_guess_segment_properties(f.buffer);
        if (length && !hb_shape_full(f.font, f.buffer, options.data(),
                                     static_cast<unsigned>(options.size()), nullptr)) return -1;
        if (!hb_buffer_allocation_successful(f.buffer)) return -1;
        hb_tag_to_string(hb_script_to_iso15924_tag(hb_buffer_get_script(f.buffer)), f.script);
        if (!length) return 0;
        f.infos = hb_buffer_get_glyph_infos(f.buffer, &f.count);
        unsigned n = 0;
        f.positions = hb_buffer_get_glyph_positions(f.buffer, &n);
        if (n != f.count || n > INT_MAX || (n && (!f.infos || !f.positions))) return -1;
        return static_cast<int>(n);
    } catch (...) { return -1; }
}

const char *xl_hb_property(void *font, int field) {
    auto &f = *static_cast<Font *>(font);
    if (field == 0) return hb_direction_to_string(hb_buffer_get_direction(f.buffer));
    if (field == 1) return f.script;
    return hb_language_to_string(hb_buffer_get_language(f.buffer));
}

int xl_hb_glyph(void *font, int i, int *cluster, int *ax, int *ay, int *dx, int *dy, int *flags) {
    auto &f = *static_cast<Font *>(font);
    if (i < 0 || static_cast<unsigned>(i) >= f.count) return -1;
    const auto &info = f.infos[i];
    const auto &pos = f.positions[i];
    *cluster = static_cast<int>(info.cluster);
    *ax = pos.x_advance;
    *ay = pos.y_advance;
    *dx = pos.x_offset;
    *dy = pos.y_offset;
    *flags = static_cast<int>(hb_glyph_info_get_glyph_flags(&info));
    return static_cast<int>(info.codepoint);
}

int xl_hb_detect(xstrview text) {
    if (!text.Size || text.Size > INT_MAX) return 0;
    auto buffer = hb_buffer_create();
    hb_buffer_add_utf8(buffer, text.Data, static_cast<int>(text.Size), 0, static_cast<int>(text.Size));
    hb_buffer_guess_segment_properties(buffer);
    int rtl = hb_buffer_get_direction(buffer) == HB_DIRECTION_RTL;
    hb_buffer_destroy(buffer);
    return rtl;
}

// Retain the original helper's scan of non-negative decimal measurements.
double xl_hb_sum(const char *values) {
    double sum = 0;
    for (const char *p = values; *p;) {
        if (*p < '0' || *p > '9') {
            ++p;
            continue;
        }
        double value = 0;
        while (*p >= '0' && *p <= '9') value = value * 10 + (*p++ - '0');
        if (*p == '.') {
            ++p;
            double fraction = 0.1;
            while (*p >= '0' && *p <= '9') {
                value += fraction * (*p++ - '0');
                fraction *= 0.1;
            }
        }
        sum += value;
    }
    return sum;
}
