#include "output_ring.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <thread>

static void verify(bool ok, int line) {
    if (!ok) {
        std::fprintf(stderr, "Output ring mismatch on line %d\n", line);
        std::exit(1);
    }
}
#define check(expr) verify((expr), __LINE__)

// Compare a small, non-power-of-two ring with a FIFO, including channel
// alignment, wraparound, backpressure, zero fill and stopped-stream discard.
static void boundaries() {
    OutputRing ring(29, 3);
    std::deque<int16_t> expected;
    uint64_t played = 0, missing = 0;
    for (int step = 0; step < 4096; ++step) {
        const size_t n = 1 + (step * 17 % 23);
        std::vector<int16_t> block(n * 3);
        for (size_t j = 0; j < block.size(); ++j) block[j] = int16_t(step + j + 1);
        bool accepted = ring.enqueue(block.data(), n);
        check(accepted == (expected.size() / 3 + n <= 29));
        if (accepted) expected.insert(expected.end(), block.begin(), block.end());
        if (step % 31 == 0) {
            ring.discard();
            expected.clear();
        }
        const size_t request = 1 + (step * 7 % 21);
        const size_t count = std::min(request, expected.size() / 3);
        std::vector<int16_t> output(request * 3, -1);
        ring.render(output.data(), request);
        for (int16_t sample : output) {
            if (expected.empty()) check(sample == 0);
            else {
                check(sample == expected.front());
                expected.pop_front();
            }
        }
        played += count;
        missing += request - count;
        check(ring.pending() == expected.size() / 3);
        check(ring.available() + ring.pending() == 29);
        check(ring.consumed() == played && ring.padded() == missing);
    }
    check(missing > 0 && played > 0);
}

int main() {
    std::fprintf(stderr, "Checking output ring\n");
    std::fflush(stderr);
    boundaries();
    std::fprintf(stderr, "FIFO comparison passed\n");
    std::fflush(stderr);
    constexpr int frames = 100003;
    OutputRing ring(257, 2);
    std::thread producer([&]() {
        for (int i = 0; i < frames;) {
            int n = std::min(53, frames - i);
            int16_t input[106];
            for (int j = 0; j < n; ++j) {
                input[2 * j] = int16_t((i + j) % 30000 + 1);
                input[2 * j + 1] = -input[2 * j];
            }
            if (ring.enqueue(input, n)) i += n;
            else std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    });
    int seen = 0;
    while (seen < frames) {
        int16_t output[74];
        ring.render(output, 37);
        bool padding = false;
        for (int j = 0; j < 37; ++j) {
            check(output[2 * j] == -output[2 * j + 1]);
            if (output[2 * j] == 0) padding = true;
            else {
                check(!padding && output[2 * j] == seen % 30000 + 1);
                ++seen;
            }
        }
        if (padding) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        if (seen && seen % 10000 < 37 && !padding) {
            std::fprintf(stderr, "Consumed %d stereo frames\n", seen);
            std::fflush(stderr);
        }
    }
    producer.join();
    check(ring.consumed() == frames && ring.pending() == 0);
}
