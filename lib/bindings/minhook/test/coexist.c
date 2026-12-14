#include "xlang_minhook.h"
#include "../vendor/minhook/include/MinHook.h"
#include "fixture.h"
#include <assert.h>
#include <stdint.h>
#include <string.h>
int main(void) {
    unsigned char bytes[] = {0x89,0xc8,0x83,0xc0,0x02,0xc3,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90};
    void *other = VirtualAlloc(NULL, 4096, MEM_COMMIT|MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    void *other_original = NULL;
    uint64_t original = 0, t;
    assert(other && fixture_init());
    memcpy(other, bytes, sizeof(bytes)); FlushInstructionCache(GetCurrentProcess(), other, sizeof(bytes));
    t = fixture_target();
    assert(MH_Initialize() == MH_OK);
    assert(MH_CreateHook(other, (void *)(uintptr_t)fixture_detour(), &other_original) == MH_OK);
    assert(MH_EnableHook(other) == MH_OK);
    assert(fixture_call((uint64_t)(uintptr_t)other, 3) == 103);
    assert(xlmh_create(t, fixture_detour(), &original) == 0);
    assert(xlmh_create((uint64_t)(uintptr_t)other, fixture_detour(), &original) == XLMH_STATE);
    assert(xlmh_enable(t) == 0 && fixture_call(t, 3) == 103);
    assert(xlmh_remove(t) == 0 && fixture_call(t, 3) == 4);
    assert(fixture_call((uint64_t)(uintptr_t)other, 3) == 103);
    assert(MH_DisableHook(other) == MH_OK);
    assert(fixture_call((uint64_t)(uintptr_t)other, 3) == 5);
    assert(MH_Uninitialize() == MH_OK);
    fixture_free(); VirtualFree(other, 0, MEM_RELEASE);
    return 0;
}
