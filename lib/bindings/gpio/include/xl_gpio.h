#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

int64_t xlgpio_request_many(int64_t chip, const int *offsets, int count,
                            int64_t output, uint64_t initial, int64_t bias, int64_t inverted, int64_t edges);
int xlgpio_group_read(int64_t fd, uint64_t mask, uint64_t *bits);
int64_t xlgpio_group_write(int64_t fd, uint64_t mask, uint64_t bits);

#ifdef __cplusplus
}
#endif
