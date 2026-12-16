#ifndef XL6_SESSION_TEST_ALLOCATOR_H
#define XL6_SESSION_TEST_ALLOCATOR_H
#include "../../../xllm/test/allocator/test_allocator.h"
void xl6SessionTestFail(size_t position);
size_t xl6SessionTestReset(void);
size_t xl6SessionTestLive(void);
#include "xlang_xllm_session.h"
unsigned int xl6SessionTestExchange(xllm_session_snapshot*, unsigned int);
bool xl6SessionTestTarget(const xllm_request*, const XL6XllmSharedMessage*, const XL6XllmSharedTools*, bool);
void xl6SessionTestStorage(unsigned int, bool);
size_t xl6SessionTestStorageReset(void);
bool xl6SessionTestCancelAfterOne(xvalue*);
void xl6SessionTestCancelReset(void);
bool xl6SessionTestNativeRestore(const void*, size_t, const void*, size_t, xllm_error*);
size_t xl6SessionTestClientRefs(const XL6XllmClient*);
bool xl6SessionTestSummarizer(xllm_session*);
bool xl6SessionTestIdlePlan(const xllm_session*);
bool xl6SessionTestBorrow(const xllm_session*, const xllm_request*, size_t);
bool xl6SessionTestBatch(bool);
#endif
