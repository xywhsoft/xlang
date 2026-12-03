#ifndef XL_CORE_PERFORMANCE_REFERENCE_H
#define XL_CORE_PERFORMANCE_REFERENCE_H

#include <stddef.h>
#include <stdint.h>

int core_perf_bytes(int64_t seed, char** data, size_t* size);
int core_perf_text(int64_t seed, char** data, size_t* size);
int64_t core_perf_reference(int64_t workload, int64_t count, int64_t seed);
uint64_t core_perf_ticks(void);
uint64_t core_perf_frequency(void);
void core_perf_begin_counts(void);
void core_perf_end_counts(int64_t workload, int64_t mode);

#endif
