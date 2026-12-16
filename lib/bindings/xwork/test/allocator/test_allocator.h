#ifndef XL6_XWORK_TEST_ALLOCATOR_H
#define XL6_XWORK_TEST_ALLOCATOR_H
#include <stdbool.h>
#include <stddef.h>

void xl6WorkTestFailAfter(size_t budget);
bool xl6WorkTestDisarm(void);
size_t xl6WorkTestLive(void);
size_t xl6WorkTestAllocations(void);
size_t xl6WorkTestRequested(void);

#endif
