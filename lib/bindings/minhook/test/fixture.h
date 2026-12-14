#include <stdint.h>
int fixture_init(void);
uint64_t fixture_target(void);
uint64_t fixture_detour(void);
int fixture_call(uint64_t address, int value);
void fixture_free(void);
