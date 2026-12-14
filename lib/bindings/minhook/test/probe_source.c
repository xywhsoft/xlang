/* Standalone compiler probe: direct TCC compilation with an external SDK. */
#include "../native/bridge.c"
#include "../native/hook.c"
#include "../native/buffer.c"
#include "../native/trampoline.c"
#include "../native/hde64.c"
#include "fixture.c"
int main(void) {
    uint64_t t, original = 0;
    if (!fixture_init()) return 1;
    t = fixture_target();
    if (fixture_call(t,3) != 4) return 2;
    if (xlmh_create(t, fixture_detour(), &original)) return 3;
    if (xlmh_enable(t)) return 4;
    if (fixture_call(t,3) != 103 || fixture_call(original,3) != 4) return 5;
    if (xlmh_disable(t) || fixture_call(t,3) != 4) return 6;
    if (xlmh_remove(t)) return 7;
    fixture_free();
    return 0;
}
