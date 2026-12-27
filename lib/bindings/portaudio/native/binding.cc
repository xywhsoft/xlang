#include <portaudio.h>
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <memory>
#include <mutex>
#include <vector>

#include "xl_portaudio.h"

namespace {
// Initialization is reference counted by PortAudio. Opening a stream takes an
// additional reference, so the caller may close the enumeration context first.
std::mutex config_lock;
constexpr size_t max_samples = 4 * 1024 * 1024;

bool parameters(PaStreamParameters &p, int id, int input, int channels) {
    const auto *info = Pa_GetDeviceInfo(id);
    if (!info || channels < 1 || channels > (input ? info->maxInputChannels : info->maxOutputChannels))
        return false;
    p.device = id;
    p.channelCount = channels;
    p.sampleFormat = paInt16;
    p.suggestedLatency = input ? info->defaultLowInputLatency : info->defaultLowOutputLatency;
    return true;
}
} // namespace

struct xl_pa_context {};

struct xl_pa_stream {
    PaStream *handle = nullptr;
    int channels = 0;
    bool input = false;
    std::vector<int16_t> buffer;
};

xl_pa_context *xl_pa_init() {
    std::lock_guard<std::mutex> guard(config_lock);
    auto ctx = std::unique_ptr<xl_pa_context>(new (std::nothrow) xl_pa_context());
    if (!ctx || Pa_Initialize() != paNoError) return nullptr;
    return ctx.release();
}

void xl_pa_shutdown(xl_pa_context *ctx) {
    if (!ctx) return;
    std::lock_guard<std::mutex> guard(config_lock);
    Pa_Terminate();
    delete ctx;
}

int xl_pa_count(xl_pa_context *) { return Pa_GetDeviceCount(); }
int xl_pa_default(xl_pa_context *, int input) {
    return input ? Pa_GetDefaultInputDevice() : Pa_GetDefaultOutputDevice();
}

const char *xl_pa_name(xl_pa_context *, int id) {
    const auto *info = Pa_GetDeviceInfo(id);
    return info && info->name ? info->name : "";
}

int xl_pa_info(xl_pa_context *, int id, int field) {
    const auto *info = Pa_GetDeviceInfo(id);
    if (!info) return -1;
    switch (field) {
    case 0: return info->maxInputChannels;
    case 1: return info->maxOutputChannels;
    case 2: return int(info->defaultSampleRate + 0.5);
    default: {
        const auto *host = Pa_GetHostApiInfo(info->hostApi);
        return host ? int(host->type) : -1;
    }
    }
}

const char *xl_pa_error(int code) { return Pa_GetErrorText(code); }

int xl_pa_supports(xl_pa_context *, int id, int input, int rate, int channels) {
    std::lock_guard<std::mutex> guard(config_lock);
    PaStreamParameters p{};
    return parameters(p, id, input, channels) &&
           Pa_IsFormatSupported(input ? &p : nullptr, input ? nullptr : &p, rate) == paFormatIsSupported;
}

xl_pa_stream *xl_pa_open(xl_pa_context *, int id, int input, int rate, int channels, int block) {
    std::lock_guard<std::mutex> guard(config_lock);
    PaStreamParameters p{};
    if (!parameters(p, id, input, channels) || block < 1 || block > 65536) return nullptr;
    auto stream = std::unique_ptr<xl_pa_stream>(new (std::nothrow) xl_pa_stream());
    if (!stream || Pa_Initialize() != paNoError) return nullptr;
    stream->input = input != 0;
    stream->channels = channels;
    if (Pa_OpenStream(&stream->handle, input ? &p : nullptr, input ? nullptr : &p,
                      rate, block, paDitherOff, nullptr, nullptr) != paNoError) {
        Pa_Terminate();
        return nullptr;
    }
    return stream.release();
}

int xl_pa_close(xl_pa_stream *s) {
    if (!s) return paNoError;
    std::lock_guard<std::mutex> guard(config_lock);
    const int result = Pa_CloseStream(s->handle);
    delete s;
    const int final = Pa_Terminate();
    return result == paNoError ? final : result;
}

int xl_pa_start(xl_pa_stream *s) {
    if (Pa_IsStreamStopped(s->handle) == 0) return paNoError;
    return Pa_StartStream(s->handle);
}

int xl_pa_stop(xl_pa_stream *s, int abort) {
    if (Pa_IsStreamStopped(s->handle) == 1) return paNoError;
    return abort ? Pa_AbortStream(s->handle) : Pa_StopStream(s->handle);
}

int xl_pa_active(xl_pa_stream *s) { return Pa_IsStreamActive(s->handle); }

int xl_pa_available(xl_pa_stream *s) {
    const auto n = s->input ? Pa_GetStreamReadAvailable(s->handle) : Pa_GetStreamWriteAvailable(s->handle);
    return int(std::min<long>(n, 0x7fffffffL));
}

double xl_pa_time(xl_pa_stream *s) { return Pa_GetStreamTime(s->handle); }

double xl_pa_latency(xl_pa_stream *s) {
    const auto *info = Pa_GetStreamInfo(s->handle);
    if (!info) return -1.0;
    return s->input ? info->inputLatency : info->outputLatency;
}

int xl_pa_write(xl_pa_stream *s, const char *data, size_t size) {
    if (s->input || !size || size > max_samples * 2 || size % (2 * s->channels)) return paBadBufferPtr;
    try {
        s->buffer.resize(size / 2);
        std::memcpy(s->buffer.data(), data, size);
        const auto n = static_cast<unsigned long>(s->buffer.size() / s->channels);
        const int result = Pa_WriteStream(s->handle, s->buffer.data(), n);
        return result == paOutputUnderflowed ? 1 : result;
    } catch (...) { return paInsufficientMemory; }
}

int xl_pa_read(xl_pa_stream *s, int frames) {
    if (!s->input || frames <= 0 || size_t(frames) > max_samples / s->channels) return paBadBufferPtr;
    try {
        s->buffer.resize(size_t(frames) * s->channels);
        const int result = Pa_ReadStream(s->handle, s->buffer.data(), frames);
        return result == paInputOverflowed ? 1 : result;
    } catch (...) { return paInsufficientMemory; }
}

xbytesview xl_pa_samples(xl_pa_stream *s) {
    return {reinterpret_cast<const unsigned char *>(s->buffer.data()), s->buffer.size() * sizeof(int16_t)};
}
