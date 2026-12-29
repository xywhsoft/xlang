#pragma once

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <vector>

// One application producer, one PortAudio consumer. The audio thread does
// not allocate, acquire a lock or call the xlang runtime.
class OutputRing {
    static_assert(std::atomic<uint64_t>::is_always_lock_free, "Requires lock-free 64-bit counters");
    const size_t capacity;
    const size_t stride;
    std::vector<unsigned char> data;
    std::atomic<uint64_t> head{0};
    std::atomic<uint64_t> tail{0};
    std::atomic<uint64_t> delivered{0};
    std::atomic<uint64_t> silence{0};

public:
    OutputRing(size_t frames, size_t channels)
        : capacity(frames), stride(channels * sizeof(int16_t)), data(frames * stride) {}

    // Only queried by the producer. The consumer can only free more space.
    size_t pending() const {
        return size_t(head.load(std::memory_order_relaxed) - tail.load(std::memory_order_acquire));
    }
    size_t available() const { return capacity - pending(); }
    uint64_t consumed() const { return delivered.load(std::memory_order_relaxed); }
    uint64_t padded() const { return silence.load(std::memory_order_relaxed); }

    bool enqueue(const void *input, size_t frames) {
        if (frames > available()) return false;
        const auto pos = head.load(std::memory_order_relaxed);
        const size_t offset = pos % capacity;
        const size_t n = std::min(frames, capacity - offset);
        std::memcpy(data.data() + offset * stride, input, n * stride);
        if (n < frames)
            std::memcpy(data.data(), static_cast<const unsigned char *>(input) + n * stride, (frames - n) * stride);
        head.store(pos + frames, std::memory_order_release);
        return true;
    }

    // Copy complete interleaved frames, then silence any unfilled tail.
    void render(void *output, size_t frames) {
        const auto pos = tail.load(std::memory_order_relaxed);
        const size_t count = std::min(frames, size_t(head.load(std::memory_order_acquire) - pos));
        const size_t offset = pos % capacity;
        const size_t n = std::min(count, capacity - offset);
        auto *dst = static_cast<unsigned char *>(output);
        std::memcpy(dst, data.data() + offset * stride, n * stride);
        if (n < count) std::memcpy(dst + n * stride, data.data(), (count - n) * stride);
        if (count < frames) {
            std::memset(dst + count * stride, 0, (frames - count) * stride);
            silence.fetch_add(frames - count, std::memory_order_relaxed);
        }
        delivered.fetch_add(count, std::memory_order_relaxed);
        tail.store(pos + count, std::memory_order_release);
    }

    // The caller must first stop the callback.
    void discard() { tail.store(head.load(std::memory_order_relaxed), std::memory_order_release); }
};
