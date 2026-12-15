#pragma once
#include <cassert>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <new>

// Fail one C++ allocation at a time. Keep the SDK's own C allocations separate.
static size_t fail_at;
static bool injected;

void *operator new(size_t n)
{
    if (fail_at && !--fail_at) {
        injected = true;
        throw std::bad_alloc();
    }
    if (void *p = std::malloc(n ? n : 1)) return p;
    throw std::bad_alloc();
}

void operator delete(void *p) noexcept { std::free(p); }
void operator delete(void *p, size_t) noexcept { std::free(p); }
