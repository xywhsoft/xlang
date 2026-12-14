#ifndef XLANG_MINHOOK_H
#define XLANG_MINHOOK_H
#include <stdint.h>
#if !defined(_WIN32) || !(defined(_M_X64) || defined(__x86_64__))
#error minhook extension requires Windows x64
#endif
#ifdef __cplusplus
extern "C" {
#endif
/* 0 success, positive values are MH_STATUS, negative are wrapper errors. */
#define XLMH_ARGUMENT (-100)
#define XLMH_BUSY (-101)
#define XLMH_STATE (-102)
#define XLMH_OWNERSHIP (-103)
/* One explicit owner per linked copy. Addresses must be live native code. */
int xlmh_create(uint64_t target, uint64_t detour, uint64_t *original);
int xlmh_enable(uint64_t target);
int xlmh_disable(uint64_t target);
/* Must only be called after all target, detour and trampoline calls quiesce. */
int xlmh_remove(uint64_t target);
#ifdef __cplusplus
}
#endif
#endif
