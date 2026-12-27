#include <whisper.h>
#include <ggml.h>
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <string>
#include <unordered_set>
#include <vector>

#include "xl_whisper.h"

namespace {
uint16_t u16(const char *p) {
    return uint16_t(uint8_t(p[0])) | (uint16_t(uint8_t(p[1])) << 8);
}

uint32_t u32(const char *p) {
    return uint32_t(u16(p)) | (uint32_t(u16(p + 2)) << 16);
}

// Check the record boundaries before handing a model to the upstream loader.
// In particular, a test model with no tensors must never pass as usable weights.
struct Reader {
    const char *p;
    size_t left;
    void skip(size_t n) {
        if (n > left) throw std::out_of_range("short whisper model");
        p += n;
        left -= n;
    }
    uint32_t next() {
        skip(4);
        return u32(p - 4);
    }
};

bool valid_model(const char *bytes, size_t size) {
    if (size < 56 || size > 1024u * 1024 * 1024 || std::memcmp(bytes, "lmgg", 4) != 0) return false;
    Reader r{bytes + 4, size - 4};
    const auto vocab = r.next(), audio = r.next(), width = r.next(), heads = r.next(), layers = r.next();
    const auto text = r.next(), tw = r.next(), th = r.next(), tl = r.next(), mels = r.next(), type = r.next();
    if (vocab < 51864 || vocab > 51866 || audio != 1500 || text != 448 || tw != width ||
        width < 384 || width > 1280 || width % 64 || heads != width / 64 || th != heads ||
        layers < 4 || layers > 32 || tl < 4 || tl > 32 || (mels != 80 && mels != 128) ||
        type > 3018 || r.next() != mels || r.next() != 201) return false;
    r.skip(mels * 201 * sizeof(float));
    const auto tokens = r.next();
    if (tokens < 50000 || tokens > vocab) return false;
    for (uint32_t i = 0; i < tokens; ++i) r.skip(r.next());
    std::unordered_set<std::string> names;
    while (r.left) {
        const auto rank = r.next(), length = r.next(), kind = r.next();
        if (rank < 1 || rank > 4 || length < 1 || length > 256 || names.size() > 4096) return false;
        switch (kind) {
        case GGML_TYPE_F32: case GGML_TYPE_F16: case GGML_TYPE_Q4_0: case GGML_TYPE_Q4_1:
        case GGML_TYPE_Q5_0: case GGML_TYPE_Q5_1: case GGML_TYPE_Q8_0: break;
        default: return false;
        }
        const auto dtype = static_cast<ggml_type>(kind);
        const size_t block = size_t(ggml_blck_size(dtype));
        size_t count = 1;
        for (uint32_t axis = 0; axis < rank; ++axis) {
            const size_t extent = r.next();
            if (!extent || extent > 0x7fffffff / count || (!axis && extent % block)) return false;
            count *= extent;
        }
        r.skip(length);
        if (!names.emplace(r.p - length, length).second) return false;
        r.skip((count / block) * ggml_type_size(dtype));
    }
    return !names.empty();
}

bool wav_payload(const char *&p, size_t &n) {
    if (n < 12 || std::memcmp(p, "RIFF", 4) || std::memcmp(p + 8, "WAVE", 4) || u32(p + 4) != n - 8)
        return false;
    const char *pcm = nullptr;
    size_t size = 0;
    bool format = false;
    for (size_t pos = 12; pos < n;) {
        if (n - pos < 8) return false;
        const char *tag = p + pos;
        const size_t length = u32(tag + 4);
        pos += 8;
        const size_t padded = length + (length & 1);
        if (padded > n - pos) return false;
        const char *data = p + pos;
        if (!std::memcmp(tag, "fmt ", 4)) {
            if (format || length < 16 || u16(data) != 1 || u16(data + 2) != 1 ||
                u32(data + 4) != WHISPER_SAMPLE_RATE || u32(data + 8) != 2 * WHISPER_SAMPLE_RATE ||
                u16(data + 12) != 2 || u16(data + 14) != 16) return false;
            format = true;
        } else if (!std::memcmp(tag, "data", 4)) {
            if (pcm) return false;
            pcm = data;
            size = length;
        }
        pos += padded;
    }
    if (!format || !pcm) return false;
    p = pcm;
    n = size;
    return true;
}
} // namespace

struct xl_whisper_model {
    whisper_context *ctx = nullptr;
    ~xl_whisper_model() { if (ctx) whisper_free(ctx); }
};

struct Segment {
    int start, end;
    std::string text;
};

struct xl_whisper_result {
    std::string language;
    std::vector<Segment> segments;
};

xl_whisper_model *xl_whisper_load(const char *bytes, size_t size) {
    try {
        if (!valid_model(bytes, size)) return nullptr;
        // The statically linked backend belongs to this extension. Keep diagnostics
        // for errors without printing a model inventory for every load.
        static const bool configured = [] {
            whisper_log_set([](ggml_log_level level, const char *text, void *) {
                if (level == GGML_LOG_LEVEL_ERROR && text) std::fputs(text, stderr);
            }, nullptr);
            return true;
        }();
        (void)configured;
        auto m = std::make_unique<xl_whisper_model>();
        auto params = whisper_context_default_params();
        params.use_gpu = false;
        params.flash_attn = false;
        m->ctx = whisper_init_from_buffer_with_params(const_cast<char *>(bytes), size, params);
        if (!m->ctx) return nullptr;
        return m.release();
    } catch (...) { return nullptr; }
}

void xl_whisper_close(xl_whisper_model *model) { delete model; }
int xl_whisper_multilingual(xl_whisper_model *model) { return whisper_is_multilingual(model->ctx); }

xl_whisper_result *xl_whisper_run(xl_whisper_model *model, const char *data, size_t size,
                                  int wave, const char *language, int translate, int threads) {
    try {
        if (threads < 1 || threads > 32 || size > 32u * 1024 * 1024) return nullptr;
        if (wave && !wav_payload(data, size)) return nullptr;
        if ((size & 1) || size < 2 * WHISPER_SAMPLE_RATE / 10 || size > 2 * WHISPER_SAMPLE_RATE * 900)
            return nullptr;
        const bool detect = !std::strcmp(language, "auto");
        if (!detect && whisper_lang_id(language) < 0) return nullptr;
        if (!xl_whisper_multilingual(model)) {
            if (translate || (!detect && std::strcmp(language, "en") != 0)) return nullptr;
            language = "en";
        }
        std::vector<float> samples(size / 2);
        for (size_t i = 0; i < samples.size(); ++i) {
            const int v = u16(data + 2 * i);
            samples[i] = float(v < 32768 ? v : v - 65536) / 32768.0f;
        }
        auto params = whisper_full_default_params(WHISPER_SAMPLING_GREEDY);
        params.n_threads = threads;
        params.language = language;
        params.translate = translate != 0;
        params.no_context = true;
        params.print_realtime = params.print_progress = params.print_timestamps = params.print_special = false;
        params.temperature_inc = 0;
        params.greedy.best_of = 1;
        auto *ctx = model->ctx;
        if (whisper_full(ctx, params, samples.data(), int(samples.size())) != 0) return nullptr;
        auto result = std::make_unique<xl_whisper_result>();
        const char *lang = whisper_lang_str(whisper_full_lang_id(ctx));
        if (!lang) return nullptr;
        result->language = lang;
        const int duration = int(samples.size() * 1000 / WHISPER_SAMPLE_RATE);
        for (int i = 0; i < whisper_full_n_segments(ctx); ++i) {
            const auto start = whisper_full_get_segment_t0(ctx, i) * 10;
            const auto end = whisper_full_get_segment_t1(ctx, i) * 10;
            const char *text = whisper_full_get_segment_text(ctx, i);
            if (!text || start < 0 || end < start) return nullptr;
            result->segments.push_back({int(std::min<int64_t>(duration, start)),
                                        int(std::min<int64_t>(duration, end)), text});
        }
        return result.release();
    } catch (...) { return nullptr; }
}

void xl_whisper_free(xl_whisper_result *result) { delete result; }
int xl_whisper_count(xl_whisper_result *result) { return int(result->segments.size()); }
const char *xl_whisper_language(xl_whisper_result *result) { return result->language.c_str(); }

const char *xl_whisper_text(xl_whisper_result *result, int index) {
    return size_t(index) < result->segments.size() ? result->segments[index].text.c_str() : "";
}

int xl_whisper_time(xl_whisper_result *result, int index, int end) {
    if (size_t(index) >= result->segments.size()) return -1;
    const auto &s = result->segments[index];
    return end ? s.end : s.start;
}
