#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <numeric>
#include <vector>

namespace whisper_audio {
constexpr int target_rate = 16000;
constexpr size_t max_size = 32u * 1024 * 1024;

inline uint16_t u16(const char *p) {
    return uint16_t(uint8_t(p[0])) | (uint16_t(uint8_t(p[1])) << 8);
}

inline uint32_t u32(const char *p) {
    return uint32_t(u16(p)) | (uint32_t(u16(p + 2)) << 16);
}

inline bool valid_format(int rate, int channels) {
    if (channels != 1 && channels != 2) return false;
    switch (rate) {
    case 8000: case 11025: case 12000: case 16000: case 22050: case 24000:
    case 32000: case 44100: case 48000: case 88200: case 96000:
        return true;
    default:
        return false;
    }
}

inline bool wav_payload(const char *&p, size_t &n, int &rate, int &channels) {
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
            if (format || length < 16 || u16(data) != 1 || u16(data + 14) != 16) return false;
            channels = u16(data + 2);
            rate = int(u32(data + 4));
            if (!valid_format(rate, channels) || u16(data + 12) != channels * 2 ||
                u32(data + 8) != uint32_t(rate * channels * 2)) return false;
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

inline int pcm16(const char *p) {
    const int v = u16(p);
    return v < 32768 ? v : v - 65536;
}

// Filter at source rate before decimation. A rational clock reuses one
// Blackman-windowed sinc kernel per phase without accumulating timing drift.
inline std::vector<float> convert(const char *data, size_t bytes, bool wave, int rate, int channels) {
    if (!data || bytes > max_size || (wave && !wav_payload(data, bytes, rate, channels))) return {};
    if (!valid_format(rate, channels) || bytes % (2 * channels)) return {};
    const int frames = int(bytes / (2 * channels));
    if (frames * 10 < rate || frames > 900 * rate) return {};
    const double scale = std::min(1.0, double(target_rate) / rate);
    const int radius = rate == target_rate ? 0 : int(std::ceil(20 / scale));
    std::vector<float> mono(frames + 2 * radius);
    for (int i = 0; i < frames; ++i, data += channels * 2) {
        const int sum = pcm16(data) + (channels == 2 ? pcm16(data + 2) : 0);
        mono[i + radius] = float(sum) / (32768.0f * channels);
    }
    if (!radius) return mono;
    // Extend the first and last frames so a constant signal stays constant.
    std::fill_n(mono.begin(), radius, mono[radius]);
    std::fill_n(mono.end() - radius, radius, mono[radius + frames - 1]);
    const int divisor = std::gcd(rate, target_rate);
    const int phases = target_rate / divisor;
    const int stride = rate / divisor;
    const int width = radius * 2;
    const double pi = std::acos(-1.0);
    const double cutoff = scale * 0.92;
    std::vector<float> kernels(phases * width);
    for (int phase = 0; phase < phases; ++phase) {
        float *kernel = kernels.data() + phase * width;
        double sum = 0;
        for (int k = 0; k < width; ++k) {
            const double offset = k + 1 - radius - double(phase) / phases;
            const double angle = pi * offset / radius;
            const double window = 0.42 + 0.5 * std::cos(angle) + 0.08 * std::cos(2 * angle);
            const double sinc = offset == 0 ? cutoff : std::sin(pi * cutoff * offset) / (pi * offset);
            kernel[k] = float(window * sinc);
            sum += kernel[k];
        }
        for (int k = 0; k < width; ++k) kernel[k] = float(kernel[k] / sum);
    }
    const int count = int((int64_t(frames) * phases + stride - 1) / stride);
    std::vector<float> out(count);
    int index = 0, phase = 0;
    for (float &sample : out) {
        const float *source = mono.data() + index + 1;
        const float *kernel = kernels.data() + phase * width;
        double sum = 0;
        for (int k = 0; k < width; ++k) sum += source[k] * kernel[k];
        sample = float(sum);
        phase += stride;
        index += phase / phases;
        phase %= phases;
    }
    return out;
}
} // namespace whisper_audio
