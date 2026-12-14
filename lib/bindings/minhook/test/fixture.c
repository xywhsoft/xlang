#include <windows.h>
#include <stdint.h>
#include <string.h>
/* Controlled x64 code: mov eax,ecx; add eax,imm8; ret, padded with NOPs. */
static unsigned char *code;
int fixture_init(void) {
    static const unsigned char target[] = {0x89,0xc8,0x83,0xc0,0x01,0xc3,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90};
    static const unsigned char detour[] = {0x89,0xc8,0x83,0xc0,0x64,0xc3,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90};
    if (code) return 0;
    code = (unsigned char*)VirtualAlloc(NULL, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!code) return 0;
    memcpy(code, target, sizeof(target)); memcpy(code + 32, detour, sizeof(detour));
    FlushInstructionCache(GetCurrentProcess(), code, 64);
    return 1;
}
uint64_t fixture_target(void) { return (uint64_t)(uintptr_t)code; }
uint64_t fixture_detour(void) { return (uint64_t)(uintptr_t)(code + 32); }
int fixture_call(uint64_t address, int value) { return ((int (*)(int))(uintptr_t)address)(value); }
void fixture_free(void) { if (code) VirtualFree(code, 0, MEM_RELEASE); code = NULL; }
