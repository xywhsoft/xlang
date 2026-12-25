#pragma once
#include <cassert>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <new>

// Fail one C++ allocation at a time. Keep the SDK's own C allocations separate.
static size_t fail_at;
static bool injected;
static size_t live_blocks;

void *operator new(size_t n)
{
    if (fail_at && !--fail_at) {
        injected = true;
        throw std::bad_alloc();
    }
    if (void *p = std::malloc(n ? n : 1)) {
        ++live_blocks;
        return p;
    }
    throw std::bad_alloc();
}

void operator delete(void *p) noexcept {
    if (p) --live_blocks;
    std::free(p);
}
void operator delete(void *p, size_t) noexcept { ::operator delete(p); }

void *operator new[](size_t n) { return ::operator new(n); }
void operator delete[](void *p) noexcept { ::operator delete(p); }
void operator delete[](void *p, size_t) noexcept { ::operator delete(p); }
