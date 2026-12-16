#ifndef XL6_XLLM_TEST_ALLOCATOR_H
#define XL6_XLLM_TEST_ALLOCATOR_H

#include <stdbool.h>
#include <stddef.h>
#include "xlang_xllm_data.h"

void xl6XllmTestInstall(void);
void xl6XllmTestFailAfter(size_t count);
bool xl6XllmTestDisarm(void);
size_t xl6XllmTestLive(void);
void xl6XllmTestReset(void);
void xl6XllmTestObserve(void);
size_t xl6XllmTestChanges(void);
bool xl6XllmTestSame(const char* text);
bool xl6XllmTestReleased(void);

int xl6XllmTestResponse(XL6XllmCompletion** output);
int xl6XllmTestInterrupted(bool timeout, bool unrelated, XL6XllmCompletion** output);

bool xl6XllmTestShared(const xllm_request* request, const XL6XllmSharedMessage* message,
                       const XL6XllmSharedTools* tools, size_t messageRefs, size_t toolRefs);

bool xl6XllmTestPublish(XL6XllmClient* client);

#endif
