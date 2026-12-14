#include "xlang_minhook.h"
#include <windows.h>
#include "private_names.h"
#include "../vendor/minhook/include/MinHook.h"

/* No heap allocation for wrapper state. MinHook has a separate private heap.
 * Fail rather than borrow an already-initialized private instance. Never call
 * the global uninitializer: no operation may affect someone else's hooks. */
static volatile LONG gate;
static int initialized;
static void *owned_target;
static int enter(void) { return InterlockedCompareExchange(&gate, 1, 0) == 0; }
static void leave(void) { InterlockedExchange(&gate, 0); }

int xlmh_create(uint64_t target, uint64_t detour, uint64_t *original)
{
    MH_STATUS status;
    void *trampoline = NULL;
    if (original) *original = 0;
    if (!target || !detour || !original) return XLMH_ARGUMENT;
    if (!enter()) return XLMH_BUSY;
    if (owned_target) { leave(); return XLMH_STATE; }
    if (!initialized) {
        status = MH_Initialize();
        if (status == MH_ERROR_ALREADY_INITIALIZED) { leave(); return XLMH_OWNERSHIP; }
        if (status != MH_OK) { leave(); return (int)status; }
        initialized = 1;
    }
    status = MH_CreateHook((void *)(uintptr_t)target, (void *)(uintptr_t)detour, &trampoline);
    if (status == MH_OK) {
        owned_target = (void *)(uintptr_t)target;
        *original = (uint64_t)(uintptr_t)trampoline;
    }
    leave();
    return (int)status;
}

static int change(uint64_t target, int action)
{
    MH_STATUS status;
    if (!target) return XLMH_ARGUMENT; /* never MH_ALL_HOOKS */
    if (!enter()) return XLMH_BUSY;
    if (!owned_target || owned_target != (void *)(uintptr_t)target) { leave(); return XLMH_STATE; }
    if (action == 0) status = MH_EnableHook(owned_target);
    else if (action == 1) status = MH_DisableHook(owned_target);
    else {
        status = MH_RemoveHook(owned_target);
        if (status == MH_OK) owned_target = NULL;
    }
    leave();
    return (int)status;
}
int xlmh_enable(uint64_t target) { return change(target, 0); }
int xlmh_disable(uint64_t target) { return change(target, 1); }
int xlmh_remove(uint64_t target) { return change(target, 2); }
